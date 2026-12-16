#!/usr/bin/env bash
# Cross-compile a target for the Pi, rsync it over, and run it. Also deploys
# the Flask page (web/).
#
#   tools/deploy.sh <ssh-host> [run|start|stop|logs] [bazel-target|web|all] [args...]
#   tools/deploy.sh <ssh-host> setup|service
#
#   setup  one-time Pi setup: installs python3-venv and tzdata, a udev rule
#          giving the ssh user /dev/spidev* and /dev/gpiochip*, and
#          ~/nfc_tracker.
#   service
#          build, copy, and install nfc-phone-tracker.service, which starts the
#          tracker and web page now and at every boot. Run again to update it.
#   run    (default) build, copy, run in this terminal; Ctrl+C stops it.
#   start  build, copy, run in the background on the Pi. It keeps running
#          after you disconnect; output goes to ~/<name>.log on the Pi.
#   stop   stop the background run (SIGTERM, so the chip powers off cleanly).
#   logs   follow the background run's log here, and append it to
#          logs/<name>.log in this repo. Ctrl+C stops following, not the app.
#
#   web    the Flask page: copies web/ to ~/nfc_tracker_web, updates its venv,
#          and serves it on port 8080. Needs python3-venv on the Pi once.
#   all    //app:nfc_timer_app and web together (start and stop only).
#
#   tools/deploy.sh nfcpi //app:nfc_timer_app
#   tools/deploy.sh nfcpi start all                      # tracker + web page
#   tools/deploy.sh nfcpi stop all
#   tools/deploy.sh nfcpi start //app:nfc_timer_app      # overnight soak
#   tools/deploy.sh nfcpi logs //app:nfc_timer_app
#   tools/deploy.sh nfcpi logs web
#
# Only setup and service use sudo (asks for your password on the Pi). Stop the
# service before using run or start: only one copy can use the reader.
#
# <ssh-host> is a Host alias from YOUR ~/.ssh/config (key-based login recommended), so no
# credentials ever live in this repo. Example ~/.ssh/config entry:
#   Host nfcpi
#     HostName <pi-ip-or-hostname>
#     User ubuntu
#     IdentityFile ~/.ssh/id_ed25519
set -euo pipefail

usage="usage: tools/deploy.sh <ssh-host> [run|start|stop|logs|setup|service] [bazel-target|web|all] [args...]"
host="${1:?$usage}"
shift
mode=run
if [[ $# -gt 0 && "$1" =~ ^(run|start|stop|logs|setup|service)$ ]]; then
  mode="$1"
  shift
fi
target="${1:-//app:nfc_timer_app}"
[[ $# -gt 0 ]] && shift

if [[ "$target" == all && ! "$mode" =~ ^(start|stop)$ ]]; then
  echo "error: 'all' only works with start or stop" >&2
  exit 1
fi
app_target="$target"
[[ "$target" == all || "$mode" == service ]] && app_target=//app:nfc_timer_app

# A cc_binary's file is named after its target.
name="${app_target##*:}"
log="~/$name.log"
# pgrep/pkill match on the first 15 characters of the process name.
proc="${name:0:15}"
# The tracker app's database folder (SQLite won't create folders).
app_setup="mkdir -p ~/nfc_tracker;"

# The web page lives in a repo-shaped folder (web/ and tools/web_venv.sh), so
# `python -m web.server` and web_venv.sh work there as they do here.
web_dir="~/nfc_tracker_web"
web_log="~/web_server.log"
web_pid="~/web_server.pid"
web_port=8080

service=nfc-phone-tracker
service_dir="~/nfc_tracker_service"

cd "$(dirname "$0")/.."

build_and_copy() {
  if [[ ! -x /usr/bin/aarch64-linux-gnu-gcc ]]; then
    echo "error: cross-compiler not installed. Run: sudo apt install g++-aarch64-linux-gnu" >&2
    exit 1
  fi
  bazel build --config=pi "$app_target"
  local bin
  bin="$(bazel cquery --config=pi --output=files "$app_target" 2>/dev/null | head -n1)"
  # rsync writes to a temp file and renames it over the old binary. A rename only needs write
  # access to the directory, so this works even if the old file is root-owned or still running.
  # It also skips the transfer entirely when the binary hasn't changed.
  # --progress: live bytes/%/speed while copying; -v: file name + "sent/received" summary
  # (if the file is unchanged, no name/progress appears, only the summary).
  echo "==> rsync $name -> $host:~/$name"
  rsync -z --times --chmod=F755 -v --progress "$bin" "$host:~/$name"
}

start_app() {
  build_and_copy
  echo "==> starting ~/$name in the background on $host, log: $log"
  # setsid + nohup detach it from this ssh session, and stdbuf -oL writes the
  # log line by line.
  ssh -t "$host" "
    if pgrep -x $proc >/dev/null; then
      echo 'error: $name is already running; stop it first' >&2; exit 1
    fi
    $app_setup
    setsid nohup stdbuf -oL ~/$name $* > $log 2>&1 < /dev/null &
    sleep 1
    pgrep -x $proc >/dev/null && echo 'started' || { echo 'error: it exited, see $log' >&2; exit 1; }
  "
}

stop_app() {
  echo "==> stopping $name on $host"
  ssh -t "$host" "pkill -x $proc && echo 'stopped' || echo 'not running'"
}

# Copies web/ (not its .venv) and installs requirements.txt into the Pi's venv.
copy_web() {
  echo "==> rsync web/ -> $host:$web_dir"
  rsync -azR --delete --exclude .venv --exclude __pycache__ \
    web tools/web_venv.sh "$host:$web_dir/"
  echo "==> updating $web_dir/web/.venv on $host"
  ssh "$host" "$web_dir/tools/web_venv.sh"
}

# The Pi's address from ~/.ssh/config, for the page link.
page_url() {
  echo "http://$(ssh -G "$host" | awk '/^hostname /{print $2}'):$web_port"
}

start_web() {
  copy_web
  echo "==> starting the web page in the background on $host, log: $web_log"
  # A pid file instead of pgrep: the process is just "python".
  ssh "$host" "
    if [ -f $web_pid ] && kill -0 \$(cat $web_pid) 2>/dev/null; then
      echo 'error: the web page is already running; stop it first' >&2; exit 1
    fi
    cd $web_dir
    setsid nohup web/.venv/bin/python -u -m web.server --port $web_port > $web_log 2>&1 < /dev/null &
    echo \$! > $web_pid
    sleep 2
    kill -0 \$(cat $web_pid) 2>/dev/null && echo 'started' || { echo 'error: it exited, see $web_log' >&2; exit 1; }
  "
  echo "==> page: $(page_url)"
}

stop_web() {
  echo "==> stopping the web page on $host"
  ssh "$host" "
    if [ -f $web_pid ] && kill \$(cat $web_pid) 2>/dev/null; then
      echo 'stopped'
    else
      echo 'not running'
    fi
    rm -f $web_pid
  "
}

setup_pi() {
  local user rules
  user="$(ssh -G "$host" | awk '/^user /{print $2}')"
  rules="SUBSYSTEM==\"spidev\", OWNER=\"$user\", MODE=\"0600\"
SUBSYSTEM==\"gpio\", KERNEL==\"gpiochip*\", OWNER=\"$user\", MODE=\"0600\""
  echo "==> one-time setup of $host (sudo asks for your password on the Pi)"
  ssh -t "$host" "
    set -e
    sudo apt-get update
    sudo apt-get install -y python3-venv tzdata
    printf '%s\n' $(printf %q "$rules") | sudo tee /etc/udev/rules.d/99-nfc-tracker.rules
    sudo udevadm control --reload-rules
    sudo udevadm trigger
    mkdir -p ~/nfc_tracker
    echo 'setup done'
  "
}

install_service() {
  build_and_copy
  copy_web
  stop_web
  stop_app
  echo "==> installing $service.service on $host (sudo asks for your password on the Pi)"
  rsync -az --delete systemd/ "$host:$service_dir/"
  # time-sync.target only waits for the clock if systemd-time-wait-sync is on.
  ssh -t "$host" "
    set -e
    $app_setup
    sed \"s|@USER@|\$(id -un)|; s|@HOME@|\$HOME|\" $service_dir/$service.service |
      sudo tee /etc/systemd/system/$service.service >/dev/null
    sudo systemctl daemon-reload
    sudo systemctl enable systemd-time-wait-sync $service
    sudo systemctl restart $service
    sleep 3
    systemctl status --no-pager $service
  "
  echo "==> page: $(page_url)"
}

# Copy the whole log so far, show its tail, then follow new lines into it.
follow_log() {
  local remote_log="$1" local_name="$2"
  mkdir -p logs
  rsync -z "$host:$remote_log" "logs/$local_name.log"
  tail -n 20 "logs/$local_name.log"
  echo "==> following $host:$remote_log (mirrored to logs/$local_name.log); Ctrl+C to stop following"
  ssh "$host" "tail -n 0 -F $remote_log" | tee -a "logs/$local_name.log"
}

case "$mode:$target" in
  setup:*) setup_pi ;;
  service:*) install_service ;;
  run:web)
    copy_web
    echo "==> serving the web page on $host: $(page_url); Ctrl+C stops it"
    ssh -t "$host" "cd $web_dir && web/.venv/bin/python -m web.server --port $web_port"
    ;;
  start:web) start_web ;;
  stop:web) stop_web ;;
  logs:web) follow_log "$web_log" web_server ;;
  start:all)
    start_app
    start_web
    ;;
  stop:all)
    stop_web
    stop_app
    ;;
  run:*)
    build_and_copy
    echo "==> running ~/$name on $host"
    ssh -t "$host" "$app_setup ~/$name $*"
    ;;
  start:*) start_app ;;
  stop:*) stop_app ;;
  logs:*) follow_log "$log" "$name" ;;
esac
