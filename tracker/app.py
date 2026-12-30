"""The tracking loop: read the duel, update the model, send it to the overlay."""

from __future__ import annotations

import asyncio
import time
from typing import Callable

from wizwalker import Client
from wizwalker.memory.memory_objects.enums import DuelPhase

from . import book, launch
from .cards import CardPictures
from .catalog import Catalog
from .model import ACTION_DONE, MISS, RESHUFFLE, DeckState, DuelState
from .reader import READ_ERRORS, Reader, Snapshot
from .store import Store
from .view import HIDE, font, place, render
from .windows import DECK_COUNTER, SETTINGS, WORLD

POLL_SECONDS = 0.1
# Until a character is in the world, each try is a search through memory.
WAITING_SECONDS = 2
# Reads can fail for a moment while the game rebuilds its lists. Only a duel that
# has been gone this long is over.
GONE_SECONDS = 1.5
WINDOWS_SECONDS = 0.3
PLAYING_OUT = (DuelPhase.execution, DuelPhase.resolution)
OVER = (DuelPhase.victory, DuelPhase.ended, DuelPhase.max)


class Overlay:
    """The named pipe to the DLL inside one specific client."""

    def __init__(self, pid: int):
        self._path = rf"\\.\pipe\w101-deck-tracker-{pid}"
        self._pipe = None
        self._last = None

    def send(self, message: str) -> None:
        if message == self._last:
            return
        try:
            if self._pipe is None:
                self._pipe = open(self._path, "wb", buffering=0)
            self._pipe.write(message.encode())
            self._last = message
        except OSError:  # not listening yet, or the game closed
            self.close()

    def close(self) -> None:
        if self._pipe is not None:
            try:
                self._pipe.close()
            except OSError:
                pass
        self._pipe = self._last = None


class Tracker:
    _playing = True  # whether a character is in the world, as far as is known

    def __init__(self, client: Client, say: Callable[[str], None] = print):
        self.client = client
        self.catalog = Catalog(
            launch.GAME / "Data" / "GameData",
            launch.PROJECT / "data" / "types.json",
            launch.RUN_DIR / "art",
        )
        launch.RUN_DIR.mkdir(exist_ok=True)
        self.cards = CardPictures(
            launch.PROJECT / "build" / "cards" / "wiz-render.exe",
            launch.GAME / "Data" / "GameData",
            launch.PROJECT / "data" / "types.json",
            launch.RUN_DIR,
        )
        self.store = Store(launch.PROJECT / "data" / "history.db")
        self.reader = Reader(client, self.catalog)
        self.overlay = Overlay(client.process_id)
        self.say = say
        self.duel: DuelState | None = None
        self._seen = 0.0
        self._windows_at = 0.0
        self._fonts: list[str] = []  # for the page on which a design is picked
        try:
            fonts = book.prepare(launch.GAME / "Data" / "GameData", launch.RUN_DIR / "book")
            self._fonts = [font(*one) for one in fonts]
        except Exception as error:  # a patch moved them; the overlay is plainer without
            say(f"none of the game's own art: {error!r}")
        self._places: list[str] = []
        self._settings_open = False
        self._preview: DuelState | None = None

    async def run(self) -> None:
        try:
            while self.client.is_running():
                await self.step()
                await asyncio.sleep(POLL_SECONDS if self.reader.in_world else WAITING_SECONDS)
        finally:
            self.overlay.close()
            self.store.close()

    async def step(self) -> None:
        try:
            snap = await self.reader.snapshot()
        except READ_ERRORS:
            snap = None
        now = time.monotonic()
        await self._find_windows(now)
        logged_out = snap is not None and not self._playing
        if logged_out:
            snap = None  # the game keeps the old duel in memory
        if snap and snap.phase in OVER:
            # Never starts a duel, so a finished one still in memory is recorded once.
            # Duel ids are no help here: the game reuses them.
            if self.duel:
                self._update(snap)
                self._finish()
        elif snap:
            if self.duel is None:
                await self._begin()
            if self.duel:
                self._seen = now
                self._update(snap)
        elif self.duel and now - self._seen > GONE_SECONDS:
            self._finish(logged_out)  # or fled, or the game moved us out
        if self.duel is None:
            await self._show_preview()

    async def _find_windows(self, now: float) -> None:
        """Note whether my character is in the world, and where the settings menu and the deck counter are."""
        if now - self._windows_at < WINDOWS_SECONDS:
            return
        self._windows_at = now
        self._places, self._settings_open = [], False
        if not self.reader.in_world:
            return
        try:
            self._playing = await self.reader.windows.exists(*WORLD)
            if settings := await self.reader.windows.box(*SETTINGS):
                self._places.append(place("settings", settings))
                self._places += self._fonts
                self._settings_open = True
            if self.duel and (counter := await self.reader.windows.box(*DECK_COUNTER)):
                self._places.append(place("counter", counter))
        except READ_ERRORS:
            pass  # windows come and go while they are read

    async def _show_preview(self) -> None:
        """Outside a duel there is only the design picker, which shows my equipped deck."""
        if not self._settings_open:
            self._preview = None
            self.overlay.send(HIDE)
            return
        if self._preview is None:
            self._preview = await self._equipped() or DuelState(DeckState({}), 0, "No deck")
        self._send(self._preview, self.store.record(self._preview.deck_id))

    def _send(self, duel: DuelState, record: tuple[int, int]) -> None:
        self.overlay.send("\n".join([render(duel, record, self.catalog, self.cards), *self._places]))
        self.cards.draw_missing()

    async def _equipped(self) -> DuelState | None:
        """A fresh duel state for my deck, or None if it could not be read."""
        try:
            name, chosen, from_gear = await self.reader.deck()
        except READ_ERRORS:
            return None
        contents = dict(chosen)
        for spell, copies in from_gear.items():
            contents[spell] = contents.get(spell, 0) + copies
        return DuelState(DeckState(contents), self.store.deck_id(name, chosen), name,
                         frozenset(from_gear) - frozenset(chosen), round=1)

    async def _begin(self) -> None:
        self.duel = await self._equipped()  # if None, tried again on the next poll
        if self.duel:
            self.say(f"duel started: {self.duel.deck_name}, {self.duel.deck.total} cards")

    def _update(self, snap: Snapshot) -> None:
        duel = self.duel
        duel.round = snap.round
        duel.pips = snap.pips
        duel.planning = snap.phase not in PLAYING_OUT
        duel.fighters.see(snap.fighters)
        duel.deck.see_hand(snap.hand)
        if snap.phase in PLAYING_OUT:
            self._apply(duel.log.playing(snap.events), snap.my_slot)
        elif snap.phase not in OVER:
            duel.log.planning(snap.events)
        self._send(duel, self.store.record(duel.deck_id))

    def _apply(self, events, my_slot: int) -> None:
        missed = False
        for event in events:
            if event.who != my_slot:
                continue
            if event.kind == MISS:
                missed = True
            elif event.kind == RESHUFFLE:
                self.duel.deck.reshuffle()
            elif event.kind == ACTION_DONE:
                if missed:
                    self.duel.deck.return_card(event.spell)
                missed = False

    def _finish(self, logged_out: bool = False) -> None:
        duel, self.duel = self.duel, None
        victory = duel.fighters.won
        if logged_out and not victory:
            victory = None  # nobody had won yet
        if victory is None:
            self.say("duel ended without a result; not recorded")
            return
        self.store.add_result(duel.deck_id, duel.round, victory)
        wins, losses = self.store.record(duel.deck_id)
        self.say(f"duel over: {'won' if victory else 'lost'}, record {wins}-{losses}")
