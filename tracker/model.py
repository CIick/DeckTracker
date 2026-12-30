"""Deck counting, draw chances and opponent casts. No game or I/O code here."""

from __future__ import annotations

from collections import Counter
from dataclasses import dataclass, field


@dataclass(frozen=True)
class HandCard:
    """A card in my hand. ``spell_id`` is unique per physical card in a duel."""

    spell_id: int
    template_id: int
    from_side_deck: bool = False  # treasure cards are drawn from a separate pile


class DeckState:
    """What is left in my deck, worked out from what I have seen drawn.

    The client is never told the contents of the shuffled deck, so this is
    "everything the deck started with, minus every card that has shown up".
    """

    def __init__(self, contents: dict[int, int]):
        self.contents = Counter({t: n for t, n in contents.items() if n > 0})
        self._drawn: dict[int, int] = {}  # spell_id -> template_id when first seen
        self._hand: tuple[HandCard, ...] = ()

    def see_hand(self, cards: list[HandCard]) -> None:
        self._hand = tuple(cards)
        for card in cards:
            if not card.from_side_deck:
                # An enchant changes a card's template; keep the one it was drawn as.
                self._drawn.setdefault(card.spell_id, card.template_id)

    def return_card(self, spell_id: int) -> None:
        """A card went back into the deck (a fizzle)."""
        self._drawn.pop(spell_id, None)

    def reshuffle(self) -> None:
        """Everything not in hand went back into the deck."""
        held = {card.spell_id for card in self._hand}
        self._drawn = {i: t for i, t in self._drawn.items() if i in held}

    @property
    def hand_size(self) -> int:
        return len(self._hand)

    @property
    def drawn(self) -> list[int]:
        """Templates of the cards drawn, oldest first."""
        return list(self._drawn.values())

    def copies(self) -> dict[int, tuple[int, int]]:
        """template_id -> (left, total). Cards I did not know about are added."""
        drawn = Counter(self._drawn.values())
        result = {}
        for template in [*self.contents, *(t for t in drawn if t not in self.contents)]:
            total = max(self.contents[template], drawn[template])
            result[template] = (total - drawn[template], total)
        return result

    @property
    def left(self) -> int:
        return sum(left for left, _ in self.copies().values())

    @property
    def total(self) -> int:
        return sum(total for _, total in self.copies().values())


def draw_chance(copies_left: int, cards_left: int) -> float:
    """Chance that the next card drawn is one of ``copies_left``."""
    return copies_left / cards_left if cards_left > 0 else 0.0


# CombatResult::kResultType values used here
START_CAST, MISS, RESHUFFLE, ACTION_DONE = 0x00, 0x17, 0x28, 0x56


@dataclass(frozen=True)
class Event:
    kind: int
    who: int  # sub-circle of the participant acting
    spell: int  # template id; for ACTION_DONE, the unique id of the card used
    address: int = 0  # where the event lives, to tell a new list from a leftover


class CastLog:
    """Turns polled event lists into "who cast what", counting each cast once.

    The game keeps a round's events alive into the next round's planning phase,
    after the round number has already moved on. Lists are therefore only read
    while a round plays out, and one that is unchanged since planning is a
    leftover from the round before.
    """

    def __init__(self) -> None:
        self.casts: dict[int, Counter[int]] = {}
        self._used = 0  # events already handled in the current list
        self._leftover: tuple[Event, ...] = ()

    def planning(self, events: list[Event]) -> None:
        self._leftover = tuple(events)
        self._used = 0

    def playing(self, events: list[Event]) -> list[Event]:
        """Count casts in the round being played; returns the events new to us."""
        if tuple(events) == self._leftover:
            return []
        new = events[self._used :]
        self._used = max(self._used, len(events))
        for event in new:
            if event.kind == START_CAST and event.spell:
                self.casts.setdefault(event.who, Counter())[event.spell] += 1
        return new


@dataclass
class Fighter:
    slot: int
    name: str
    health: int
    mine: bool  # on my team


class Fighters:
    """Everyone who has been in the duel, with the health they were last seen at.

    The game drops a defeated opponent from its list. It is kept here so its
    casts stay on screen and the result can still be worked out.
    """

    def __init__(self) -> None:
        self._by_slot: dict[int, Fighter] = {}
        self._present: set[int] = set()

    def see(self, present: list[Fighter]) -> None:
        self._present = {f.slot for f in present}
        self._by_slot.update({f.slot: f for f in present})

    @property
    def foes(self) -> list[Fighter]:
        return [f for f in self._by_slot.values() if not f.mine]

    @property
    def won(self) -> bool | None:
        """True if every opponent was seen to go down, False if one still stands
        (I died or fled). None if living opponents just vanished, which happens
        when a duel is torn down after a disconnect: that is not a result.
        """
        standing = [f for f in self.foes if f.health > 0]
        if self.foes and not standing:
            return True
        return False if any(f.slot in self._present for f in standing) else None


@dataclass(frozen=True)
class Pips:
    normal: int = 0
    power: int = 0  # worth two for spells of my own school
    shadow: int = 0
    school: str = ""


@dataclass
class DuelState:
    deck: DeckState
    deck_id: int
    deck_name: str
    gear: frozenset[int] = frozenset()  # templates only my gear provides
    round: int = 0
    pips: Pips = Pips()
    planning: bool = True  # choosing a card, rather than watching the round play out
    fighters: Fighters = field(default_factory=Fighters)
    log: CastLog = field(default_factory=CastLog)
