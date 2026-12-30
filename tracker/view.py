"""Turns the duel state into the text message the overlay script draws.

One line per item, fields separated by tabs (see midas/mods/deck_tracker.luau).
"""

from __future__ import annotations

from collections import Counter
from typing import Protocol

from .model import DuelState, draw_chance


class Spells(Protocol):
    def spell(self, template_id: int): ...
    def art(self, image: str) -> str: ...
    def icon(self, image: str) -> str: ...


HIDE = "hide"


def _order(row: list) -> tuple:
    """By cost, then name; a row starts with the list of spells it stands for."""
    return row[0][0].sort_cost, row[0][0].name


def _line(*fields) -> str:
    return "\t".join(str(f).replace("\t", " ").replace("\n", " ") for f in fields)


class Cards(Protocol):
    def file(self, spell, from_gear: bool) -> str: ...


def _pictures(cards: Cards, spells: list, gear: frozenset[int] = frozenset()) -> str:
    """The pictures that are ready, for a row that stands for these spells."""
    files = [cards.file(spell, spell.template_id in gear) for spell in spells]
    return "|".join(f for f in files if f)


def place(name: str, box: tuple[float, ...]) -> str:
    """Where one of the game's own windows is, in fractions of the frame."""
    return _line(name, *(f"{part:.5f}" for part in box))


def font(name: str, height: str, widths: str) -> str:
    """The size of the letters in one of the game's fonts (see book.py)."""
    return _line("font", name, height, widths)


def render(duel: DuelState, record: tuple[int, int], spells: Spells, cards: Cards) -> str:
    left, total = duel.deck.left, duel.deck.total
    lines = [
        _line("deck", duel.deck_name, *record),
        _line("round", duel.round),
        _line("count", duel.deck.hand_size, left, total),
        _line("pips", duel.pips.normal, duel.pips.power, duel.pips.shadow, duel.pips.school),
        _line("phase", "planning" if duel.planning else "playing"),
    ]

    # Versions of a spell that look the same to the player share a row.
    rows: dict[tuple[str, str], list] = {}
    for template, (copies, of) in duel.deck.copies().items():
        info = spells.spell(template)
        row = rows.setdefault((info.name, info.cost), [[], 0, 0])
        row[0].append(info)
        row[1] += copies
        row[2] += of
    numbers: dict[int, int] = {}  # template -> its row
    for number, (same, copies, of) in enumerate(sorted(rows.values(), key=_order), 1):
        info = same[0]
        numbers.update((spell.template_id, number) for spell in same)
        chance = f"{100 * draw_chance(copies, left):.0f}"
        lines.append(
            _line("card", info.cost, info.name, info.school, spells.art(info.image), copies, of, chance,
                  _pictures(cards, same, duel.gear), info.kind, spells.icon(info.image))
        )
    lines.append(_line("drawn", *(numbers[template] for template in duel.deck.drawn)))

    for fighter in duel.fighters.foes:
        lines.append(_line("foe", fighter.name))
        merged: dict[tuple[str, str], list] = {}
        for template, times in duel.log.casts.get(fighter.slot, Counter()).items():
            info = spells.spell(template)
            row = merged.setdefault((info.name, info.cost), [[], 0])
            row[0].append(info)
            row[1] += times
        for same, times in sorted(merged.values(), key=_order):
            info = same[0]
            lines.append(
                _line("cast", info.cost, info.name, info.school, spells.art(info.image), times,
                      _pictures(cards, same))
            )
    return "\n".join(lines)
