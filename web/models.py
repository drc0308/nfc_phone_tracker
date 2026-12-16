"""Database models. The C++ app owns the schema and writes the rows."""

from __future__ import annotations

from flask_sqlalchemy import SQLAlchemy

db = SQLAlchemy()


class TagTable(db.Model):
  """One row per tag per local day; must match the C++ CREATE TABLE."""
  __tablename__ = 'tag_table'

  tag_id = db.Column(db.String, primary_key=True)  # hex UID
  date = db.Column(db.String, primary_key=True)  # local "YYYY-MM-DD"
  time_s = db.Column(db.Integer, nullable=False)  # that day's total
