"""Reads duel state from our client through wizwalker, without hooking it.

Only memory reads are used. That leaves the game's code untouched and lets the
tracker run next to another wizwalker program that does use hooks.
"""

from __future__ import annotations

import struct
from dataclasses import dataclass

from wizwalker import Client
from wizwalker.constants import Primitive
from wizwalker.errors import WizWalkerMemoryError
from wizwalker.memory.memory_objects.client_duel_manager import DynamicClientDuelManager
from wizwalker.memory.memory_objects.client_object import DynamicClientObject
from wizwalker.memory.memory_objects.combat_event import CombatEvent
from wizwalker.memory.memory_objects.enums import DuelPhase

from .catalog import Catalog
from .model import Event, Fighter, HandCard, Pips
from .windows import Windows

# The part of GameClient that holds my character's id and the object tree. The
# exact offsets move with game patches, so they are found by content instead.
REGION_START, REGION_SIZE = 0x20000, 0x4000


@dataclass
class Snapshot:
    phase: DuelPhase
    round: int
    hand: list[HandCard]
    fighters: list[Fighter]
    my_slot: int
    events: list[Event]
    pips: Pips = Pips()


class Reader:
    def __init__(self, client: Client, catalog: Catalog):
        self.client = client
        self.catalog = catalog
        self._offsets: tuple[int, int] | None = None  # of the object tree, of my id
        self._duel_manager: int | None = None
        self._names: dict[int, str] = {}
        self.windows = Windows(client.hook_handler)

    @property
    def in_world(self) -> bool:
        """Whether a character has been found since the client started."""
        return self._offsets is not None

    # --- my character

    async def _find_offsets(self) -> tuple[int, int] | None:
        """Find a pointer to the object tree that contains an id also stored here."""
        base = await self.client.game_client.read_base_address()
        raw = await self.client.hook_handler.read_bytes(base + REGION_START, REGION_SIZE)
        values = struct.unpack(f"<{REGION_SIZE // 8}Q", raw)
        where = {v: i * 8 for i, v in reversed(list(enumerate(values))) if v}
        for index, pointer in enumerate(values):
            if not 0x10000 < pointer < 0x7FFFFFFFFFFF or pointer % 8:
                continue
            root = DynamicClientObject(self.client.hook_handler, pointer)
            try:
                if await root.read_value_from_offset(208, Primitive.uint64):
                    continue  # has a parent, so it is not the root
                for child in await root.children():
                    ident = await child.global_id_full()
                    if ident in where and await child.try_get_equipment_behavior():
                        return REGION_START + index * 8, REGION_START + where[ident]
            except Exception:
                continue  # not an object at all
        return None

    async def _objects(self) -> tuple[int, list[DynamicClientObject]]:
        """(my global id, every object in the zone)"""
        if self._offsets is None:
            self._offsets = await self._find_offsets()
            if self._offsets is None:
                raise LookupError("no character in the world yet")
        root_at, id_at = self._offsets
        game = self.client.game_client
        root = await game.read_value_from_offset(root_at, Primitive.uint64)
        mine = await game.read_value_from_offset(id_at, Primitive.uint64)
        if not root:
            raise LookupError("not in the world")
        return mine, await DynamicClientObject(self.client.hook_handler, root).children()

    async def _me(self) -> DynamicClientObject:
        mine, objects = await self._objects()
        for item in objects:
            if await item.global_id_full() == mine:
                return item
        raise LookupError("my character is not loaded")

    async def deck(self) -> tuple[str, dict[int, int], dict[int, int]]:
        """(deck name, cards I put in it, cards added by my gear)"""
        equipment = await (await self._me()).try_get_equipment_behavior()
        name, chosen, from_gear, excluded = "Deck", {}, {}, []
        for item in await equipment.item_list():
            template = await DynamicClientObject(
                self.client.hook_handler, await item.read_base_address()
            ).object_template()
            if template is None:
                continue
            for spell, copies in self.catalog.item_cards(await template.template_id()).items():
                from_gear[spell] = from_gear.get(spell, 0) + copies
            if await item.search_behavior_by_name("BasicDeckBehavior"):
                name = self.catalog.translate(await template.display_name()) or name
        behavior = await (await self._me()).try_get_deck_behavior()
        if behavior:
            for entry in await behavior.deck_contents():
                spell = entry["template_id"]
                chosen[spell] = chosen.get(spell, 0) + entry["quantity"]
            excluded = await behavior.exclusion_list()
        for spell, copies in excluded:
            if spell in from_gear:
                from_gear[spell] = max(0, from_gear[spell] - copies)
        return name, chosen, from_gear

    # --- the duel

    async def _duels(self):
        handler = self.client.hook_handler
        if self._duel_manager is None:
            # same instruction wizwalker's CurrentDuel looks for
            at = await handler.pattern_scan(
                rb".......\xE8....\x90.......\x48\x85\xC9\x74.\x0F\x28\x45",
                module="WizardGraphicalClient.exe",
            )
            self._duel_manager = at + 7 + await handler.read_typed(at + 3, Primitive.int32)
        manager = await handler.read_typed(self._duel_manager, Primitive.uint64)
        if not manager:
            return []
        return (await DynamicClientDuelManager(handler, manager).duelmap()).values()

    async def _name(self, owner: int, objects) -> str:
        if owner not in self._names:
            for item in objects:
                if await item.global_id_full() == owner:
                    template = await item.object_template()
                    code = await template.display_name() if template else ""
                    if name := code and self.catalog.translate(code):
                        self._names[owner] = name
                    break
        return self._names.get(owner, "Opponent")

    async def snapshot(self) -> Snapshot | None:
        """The duel I am in, or None. Raises if memory changed while reading."""
        mine, objects = await self._objects()
        for duel in await self._duels():
            people = await duel.participant_list()
            owners = [await p.owner_id_full() for p in people]
            if mine not in owners:
                continue
            me = people[owners.index(mine)]
            my_team, my_slot = await me.team_id(), await me.subcircle()

            hand = []
            if cards := await me.hand():
                for card in await cards.spell_list():
                    hand.append(
                        HandCard(
                            await card.spell_id(),
                            await card.template_id(),
                            await card.treasure_card() or await card.side_board(),
                        )
                    )
            fighters = []
            for person, owner in zip(people, owners):
                is_mine = await person.team_id() == my_team
                fighters.append(
                    Fighter(
                        await person.subcircle(),
                        "" if is_mine else await self._name(owner, objects),
                        await person.player_health(),
                        is_mine,
                    )
                )
            events = []
            if resolver := await duel.combat_resolver():
                for event in await resolver.event_list():
                    events.append(await self._event(event))
            return Snapshot(
                await duel.duel_phase(), await duel.round_num(), hand, fighters, my_slot, events,
                await self._pips(me),
            )
        return None

    async def _pips(self, me) -> Pips:
        count = await me.pip_count()
        if count is None:
            return Pips()
        return Pips(
            await count.generic_pips(), await count.power_pips(), await count.shadow_pips(),
            self.catalog.school(await me.primary_magic_school_id()),
        )

    @staticmethod
    async def _event(event: CombatEvent) -> Event:
        return Event(
            await event.result_type(),
            await event.participant_subcircle(),
            await event.spell_template_id(),
            await event.read_base_address(),
        )


READ_ERRORS = (WizWalkerMemoryError, LookupError, ValueError, UnicodeDecodeError)
