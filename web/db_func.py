"""Queries on tag_table, used by the routes in app.py."""

from __future__ import annotations

import datetime

from web.models import db, TagTable


def list_tag_ids() -> list[str]:
  """Returns every tag id in the database, sorted."""
  rows = db.session.query(TagTable.tag_id).distinct().order_by(TagTable.tag_id)
  return [row.tag_id for row in rows]


def get_time_s(tag_id: str, date: str) -> int:
  """Returns a tag's total seconds for one day, or 0 if there's no row."""
  row = TagTable.query.filter_by(tag_id=tag_id, date=date).first()
  return row.time_s if row else 0


def get_daily_time_s(tag_id: str, days: int) -> list[dict]:
  """Returns the last `days` days (today included), oldest first.

  Days without a row are 0, so the chart has no gaps.
  """
  today = datetime.date.today()
  dates = [(today - datetime.timedelta(days=n)).isoformat()
           for n in range(days - 1, -1, -1)]
  rows = TagTable.query.filter(TagTable.tag_id == tag_id,
                               TagTable.date >= dates[0]).all()
  time_by_date = {row.date: row.time_s for row in rows}
  return [{'date': d, 'seconds': time_by_date.get(d, 0)} for d in dates]
