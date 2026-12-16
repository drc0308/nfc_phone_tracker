"""Flask app: the status page and the JSON API that static/main.js calls.

The JSON shapes in the route docstrings are what main.js expects; change both
together.
"""

from __future__ import annotations

import datetime
import os
import time

import flask

from web import db_func
from web import status
from web.models import db

# Override with environment variables, e.g. NFC_DB=/tmp/test.db.
DEFAULT_DB_PATH = os.path.expanduser('~/nfc_tracker/tracker.db')
DEFAULT_SOCK_PATH = '/tmp/nfc-tracker.sock'
# Decides when a day starts; kTimezone in app/config.h must match.
TIMEZONE = 'America/New_York'


def create_app() -> flask.Flask:
  """Builds the Flask app; the server and `flask --app` both call this."""
  os.environ['TZ'] = TIMEZONE
  time.tzset()
  app = flask.Flask(__name__)
  app.config['DB_PATH'] = os.environ.get('NFC_DB', DEFAULT_DB_PATH)
  app.config['SOCK_PATH'] = os.environ.get('NFC_SOCK', DEFAULT_SOCK_PATH)
  # Read-only: only the C++ app writes.
  app.config['SQLALCHEMY_DATABASE_URI'] = (
      f"sqlite:///file:{app.config['DB_PATH']}?mode=ro&uri=true")
  db.init_app(app)

  @app.get('/')
  def index():
    """The status page.

    Renders templates/index.html with `uids` (list[str]) for the tag
    dropdown.
    """
    return flask.render_template('index.html', uids=db_func.list_tag_ids())

  @app.get('/api/active')
  def api_active():
    """The tag on the reader now, from status.get_active().

    Returns JSON:
      {"running": bool, "uid": str | null, "today_seconds": int}
    today_seconds comes from db_func.get_time_s() for today's local date, and
    is 0 when uid is null.
    """
    active = status.get_active(app.config['SOCK_PATH'])
    today = datetime.date.today().isoformat()
    active['today_seconds'] = (
        db_func.get_time_s(active['uid'], today) if active['uid'] else 0)
    return flask.jsonify(active)

  @app.get('/api/tags')
  def api_tags():
    """Every tag in the database.

    Returns JSON: {"uids": [str, ...]}
    """
    return flask.jsonify(uids=db_func.list_tag_ids())

  @app.get('/api/stats/<uid>')
  def api_stats(uid: str):
    """Daily totals for one tag; query parameter `days` (default 7).

    Returns JSON:
      {"uid": str, "days": [{"date": "YYYY-MM-DD", "seconds": int}, ...]}
    Oldest day first, every day present (0 if no row), from
    db_func.get_daily_time_s().
    """
    days = min(max(flask.request.args.get('days', 7, type=int), 1), 366)
    return flask.jsonify(uid=uid, days=db_func.get_daily_time_s(uid, days))

  return app
