"""Where a few of the game's own windows are, by memory reads alone.

wizwalker finds the window tree by hooking game code. Here it is found through a
global the game's code keeps loading it from, so nothing in the game is changed.
"""

from __future__ import annotations

import struct
import time
from collections import Counter

from wizwalker.constants import Primitive
from wizwalker.errors import PatternFailed
from wizwalker.memory.memory_objects.window import DynamicWindow

# mov rcx, [global]; mov rcx, [rcx + offset]; call. Dozens of places do this for
# the root window.
LOADS_ROOT = rb"\x48\x8B\x0D....\x48\x8B\x89.\x01\x00\x00\xE8"

# The health globe and the rest around it. The game makes it when a character enters the world and removes it
# on logout; WorldView itself stays, and holds the character page too.
WORLD = ("WorldView", "windowHUD")
# The menu at the bottom of the settings page: Quit, Idle, Help, OK. The Realms and
# Credits pages do not have it.
SETTINGS = ("WorldView", "DeckConfiguration", "SettingPage", "ButtonBackground")
DECK_COUNTER = (
    "WorldView", "PlanningPhase", "Alignment", "PlanningPhaseSubWindow", "SpellSelection", "Hand", "DeckCounter",
)

# How long to wait before searching again when the search found nothing.
RETRY_SECONDS = 30

# x, y, width and height as fractions of the frame, so the frame's size does not matter
Box = tuple[float, float, float, float]


class Windows:
    def __init__(self, handler):
        self._handler = handler
        self._root_at: tuple[int, int] | None = None  # the global, and the offset inside what it points to
        self._search_after = 0.0

    async def _follow(self, at: int, offset: int) -> DynamicWindow | None:
        holder = await self._handler.read_typed(at, Primitive.uint64)
        root = await self._handler.read_typed(holder + offset, Primitive.uint64) if holder else 0
        return DynamicWindow(self._handler, root) if root else None

    async def _root(self) -> DynamicWindow:
        if self._root_at is None:
            if time.monotonic() < self._search_after:
                raise LookupError("the game's windows were not found")
            self._search_after = time.monotonic() + RETRY_SECONDS
            places = await self._handler.pattern_scan(
                LOADS_ROOT, module="WizardGraphicalClient.exe", return_multiple=True
            )
            found = Counter()
            for place in places:
                code = await self._handler.read_bytes(place, 14)
                found[place + 7 + struct.unpack_from("<i", code, 3)[0], struct.unpack_from("<I", code, 10)[0]] += 1
            for candidate, _ in found.most_common(5):
                try:
                    window = await self._follow(*candidate)
                    if window and await window.name() == "Root":
                        self._root_at = candidate
                        break
                except Exception:
                    continue  # that global was something else
            else:
                raise PatternFailed(LOADS_ROOT)
        root = await self._follow(*self._root_at)
        if root is None:
            raise LookupError("the game has no windows yet")
        return root

    async def exists(self, *path: str) -> bool:
        """Whether there is a window at the end of this path, visible or not."""
        found = [await self._root()]
        for name in path:
            found = [child for window in found for child in await window.children() if await child.name() == name]
        return bool(found)

    async def box(self, *path: str) -> Box | None:
        """The window at the end of a path of names from the root; None unless all of it is visible."""
        window = await self._root()
        frame = await window.window_rectangle()
        x = y = 0
        for name in path:
            for child in await window.children():
                if await child.name() == name and await child.is_visible():
                    window = child
                    break
            else:
                return None
            area = await window.window_rectangle()  # relative to its parent
            x, y = x + area.x1, y + area.y1
        width, height = frame.x2 + 1, frame.y2 + 1
        return x / width, y / height, (area.x2 - area.x1) / width, (area.y2 - area.y1) / height
