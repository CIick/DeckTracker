"""Pictures of whole cards, drawn as the game draws them, for hovering over a row.

The drawing is done by wiz-render, a separate program that is not in this repo
and reads the installed game's files. Without it there are no such pictures. Pictures are kept between duels;
a game patch changes the folder they go in, so they are drawn afresh.
"""

from __future__ import annotations

import asyncio
import os
import subprocess
import tempfile
from pathlib import Path

from .catalog import SpellInfo


class CardPictures:
    def __init__(self, renderer: Path, game_data: Path, types: Path, run_dir: Path):
        self._renderer, self._run_dir = renderer, run_dir
        self._env = dict(os.environ, WIZ_GAMEDATA=str(game_data), WIZ_TYPEDUMP=str(types))
        patch = int((game_data / "Root.wad").stat().st_mtime)
        self._folder = run_dir / "cards" / str(patch)
        self._ready: set[str] = set()
        self._wanted: dict[str, str] = {}  # file stem -> line for the renderer
        self._failed: set[str] = set()
        self._task: asyncio.Task | None = None

    def file(self, spell: SpellInfo, from_gear: bool) -> str:
        """The picture's path inside the run folder, or "" while there is none.

        Asking for a missing one queues it for ``draw_missing``.
        """
        options = [
            name
            for name, on in (("item", from_gear), ("treasure", spell.treasure), ("cloaked", spell.cloaked))
            if on
        ]
        stem = "_".join([str(spell.template_id), *options])
        path = self._folder / f"{stem}.png"
        if stem not in self._ready:
            if not path.exists():
                if stem not in self._failed:
                    self._wanted[stem] = f"{spell.template_id} | {' '.join(options)} label={stem}"
                return ""
            self._ready.add(stem)
        return path.relative_to(self._run_dir).as_posix()

    def draw_missing(self) -> None:
        """Start drawing whatever is queued, without holding up the tracker."""
        if self._wanted and (self._task is None or self._task.done()):
            batch, self._wanted = self._wanted, {}
            self._task = asyncio.create_task(self._draw(batch))

    async def _draw(self, batch: dict[str, str]) -> None:
        try:
            self._folder.mkdir(parents=True, exist_ok=True)
            # Drawn elsewhere and moved in, so nobody ever loads half a picture.
            with tempfile.TemporaryDirectory(dir=self._folder) as temp:
                listing = Path(temp) / "list.txt"
                listing.write_text("\n".join(batch.values()), encoding="utf-8")
                process = await asyncio.create_subprocess_exec(
                    self._renderer, "render", "--list", listing, "--out", temp,
                    env=self._env, creationflags=subprocess.CREATE_NO_WINDOW,
                    stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                )
                await process.wait()
                for stem in batch:
                    drawn = Path(temp) / f"{stem}.png"
                    if drawn.exists():
                        os.replace(drawn, self._folder / drawn.name)
        except OSError:
            pass  # the renderer is not built, or a file was busy: no picture
        self._failed |= {s for s in batch if not (self._folder / f"{s}.png").exists()}
