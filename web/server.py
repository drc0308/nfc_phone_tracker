"""Serves the app with waitress (Flask's own server is for development only).

  python -m web.server [--host 0.0.0.0] [--port 8080]
  bazel run //web:server -- --port 8080
"""

from __future__ import annotations

import argparse
import os

import waitress

from web import app as web_app


def main() -> None:
  parser = argparse.ArgumentParser(description=__doc__)
  parser.add_argument('--host', default=os.environ.get('NFC_WEB_HOST',
                                                       '0.0.0.0'))
  parser.add_argument('--port', type=int,
                      default=int(os.environ.get('NFC_WEB_PORT', '8080')))
  args = parser.parse_args()
  waitress.serve(web_app.create_app(), host=args.host, port=args.port)


if __name__ == '__main__':
  main()
