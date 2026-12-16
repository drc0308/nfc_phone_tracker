#!/usr/bin/env bash
# Creates (or updates) web/.venv from web/requirements.txt.
# Run on the Pi after deploying web/, and on WSL for the editor:
#   tools/web_venv.sh
# Needs python3-venv once (tools/deploy.sh <ssh-host> setup installs it).
set -euo pipefail

cd "$(dirname "$0")/.."
# Checks for pip, not python: a failed `venv` (no python3-venv) leaves python
# without pip, so rebuild that.
if [[ ! -x web/.venv/bin/pip ]]; then
  rm -rf web/.venv
  python3 -m venv web/.venv
fi
web/.venv/bin/pip install --upgrade pip
web/.venv/bin/pip install -r web/requirements.txt
echo "==> ready: web/.venv/bin/python -m web.server"
