"""Win-loss history, kept between sessions in a small SQLite database."""

from __future__ import annotations

import hashlib
import sqlite3
import time
from pathlib import Path

SCHEMA = """
CREATE TABLE IF NOT EXISTS deck (
    id INTEGER PRIMARY KEY,
    fingerprint TEXT NOT NULL UNIQUE,
    name TEXT NOT NULL
);
CREATE TABLE IF NOT EXISTS deck_card (
    deck_id INTEGER NOT NULL REFERENCES deck(id),
    template_id INTEGER NOT NULL,
    copies INTEGER NOT NULL,
    PRIMARY KEY (deck_id, template_id)
);
CREATE TABLE IF NOT EXISTS duel (
    id INTEGER PRIMARY KEY,
    deck_id INTEGER NOT NULL REFERENCES deck(id),
    ended_at INTEGER NOT NULL,
    rounds INTEGER NOT NULL,
    won INTEGER NOT NULL CHECK (won IN (0, 1))
);
"""


def fingerprint(cards: dict[int, int]) -> str:
    """The same for the same cards in any order; changes when a card changes."""
    text = ",".join(f"{t}x{n}" for t, n in sorted(cards.items()) if n > 0)
    return hashlib.sha256(text.encode()).hexdigest()


class Store:
    def __init__(self, path: Path | str):
        self.db = sqlite3.connect(path)
        self.db.executescript(SCHEMA)

    def deck_id(self, name: str, cards: dict[int, int]) -> int:
        mark = fingerprint(cards)
        with self.db:
            added = self.db.execute(
                "INSERT OR IGNORE INTO deck (fingerprint, name) VALUES (?, ?)", (mark, name)
            ).rowcount
            (deck,) = self.db.execute(
                "SELECT id FROM deck WHERE fingerprint = ?", (mark,)
            ).fetchone()
            if added:
                self.db.executemany(
                    "INSERT INTO deck_card VALUES (?, ?, ?)",
                    [(deck, t, n) for t, n in cards.items() if n > 0],
                )
        return deck

    def add_result(self, deck_id: int, rounds: int, won: bool) -> None:
        with self.db:
            self.db.execute(
                "INSERT INTO duel (deck_id, ended_at, rounds, won) VALUES (?, ?, ?, ?)",
                (deck_id, int(time.time()), rounds, int(won)),
            )

    def record(self, deck_id: int) -> tuple[int, int]:
        wins, total = self.db.execute(
            "SELECT COALESCE(SUM(won), 0), COUNT(*) FROM duel WHERE deck_id = ?", (deck_id,)
        ).fetchone()
        return wins, total - wins

    def close(self) -> None:
        self.db.close()
