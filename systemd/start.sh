#!/usr/bin/env bash
# Run by nfc-phone-tracker.service: starts the tracker and the web page, and
# exits when either one does, so systemd can restart both.
stdbuf -oL ~/nfc_timer_app &  # -oL: send each log line right away
cd ~/nfc_tracker_web
web/.venv/bin/python -u -m web.server &
wait -n  # exits with the status of whichever stopped first
