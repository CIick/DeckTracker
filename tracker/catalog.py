"""Spell names, costs, schools and card art, read from the game's Root.wad."""

from __future__ import annotations

import io
from dataclasses import dataclass
from functools import cache, cached_property
from pathlib import Path

from katsuba import op, wad
from PIL import Image


def _text(value) -> str:
    return value.decode("utf-8", "replace") if isinstance(value, bytes) else str(value or "")


@dataclass(frozen=True)
class SpellInfo:
    template_id: int
    name: str
    cost: str
    sort_cost: int
    school: str
    image: str
    treasure: bool = False
    cloaked: bool = False
    kind: str = ""  # Damage, Heal, Charm, Ward, Jinx and so on


class Catalog:
    # Art is trimmed to the shape of a tracker row.
    ART_SIZE = (160, 40)

    def __init__(self, game_data: Path, types: Path, art_dir: Path):
        self._wad = wad.Archive.mmap(str(game_data / "Root.wad"))
        self._shared = wad.Archive.mmap(str(game_data / "_Shared-WorldData.wad"))
        options = op.SerializerOptions()
        options.flags = op.STATEFUL_FLAGS
        options.shallow = False
        options.skip_unknown_types = True
        self._reader = op.Serializer(options, op.TypeList.open(str(types)))
        self._art_dir = art_dir

    def _load(self, path: str):
        data = bytes(self._wad[path])
        return self._reader.deserialize(data[4:] if data[:4] == b"BINd" else data)

    @cached_property
    def _files(self) -> dict[int, str]:
        entries = self._load("TemplateManifest.xml").get("m_serializedTemplates")
        return {e.get("m_id"): _text(e.get("m_filename")) for e in entries}

    @cached_property
    def _spell_files(self) -> dict[str, int]:
        """Spell name -> template id, for gear that grants cards by name."""
        return {
            path.rsplit("/", 1)[-1].removesuffix(".xml"): number
            for number, path in self._files.items()
            if path.startswith("Spells/")
        }

    @cache
    def _strings(self, table: str) -> dict[str, str]:
        try:
            lines = bytes(self._wad[f"Locale/en-US/{table}.lang"]).decode("utf-16").splitlines()
        except Exception:
            return {}
        # after a header line: key, translator note, text, repeating
        return dict(zip(lines[1::3], lines[3::3]))

    def translate(self, code: str) -> str | None:
        """Text for a code such as ``Spells_00000129``."""
        table, _, key = code.partition("_")
        return self._strings(table).get(key)

    @cache
    def spell(self, template_id: int) -> SpellInfo:
        path = self._files.get(template_id)
        try:
            data = self._load(path)
        except Exception:
            return SpellInfo(template_id, f"Unknown {template_id}", "?", 99, "", "")
        rank = data.get("m_spellRank")
        pips = rank.get("m_spellRank") if rank else 0
        shadow = rank.get("m_shadowPips") if rank else 0
        x_pips = bool(rank and rank.get("m_xPipSpell"))
        return SpellInfo(
            template_id,
            self.translate(_text(data.get("m_displayName"))) or _text(data.get("m_name")),
            "X" if x_pips else f"{pips}+{shadow}" if shadow else str(pips),
            14 if x_pips else pips + shadow,
            _text(data.get("m_sMagicSchoolName")),
            _text(data.get("m_imageName")).replace("\\", "/").rsplit("/", 1)[-1],
            bool(data.get("m_Treasure")),
            bool(data.get("m_cloaked")),
            _text(data.get("m_sTypeName")),
        )

    @cache
    def item_cards(self, template_id: int) -> dict[int, int]:
        """Cards a piece of gear puts in the deck: template id -> copies."""
        cards: dict[int, int] = {}
        path = self._files.get(template_id)
        if not path:
            return cards
        for effect in self._load(path).get("m_equipEffects") or []:
            if effect is None or _text(effect.get("m_effectName")) != "ProvideSpell":
                continue
            spell = self._spell_files.get(_text(effect.get("m_spellName")))
            if spell:
                cards[spell] = cards.get(spell, 0) + int(effect.get("m_numSpells") or 1)
        return cards

    @cached_property
    def _pictures(self) -> dict[str, tuple[wad.Archive, str]]:
        """Card images by lower-case file name; the data is loose about case."""
        return {
            path.rsplit("/", 1)[-1].lower(): (archive, path)
            for archive in (self._shared, self._wad)
            for path in archive.iter_glob("GUI/SummonedImages/*")
        }

    @cache
    def school(self, template_id: int) -> str:
        """Name of a magic school from its template id, e.g. ``Fire``."""
        path = self._files.get(template_id, "")
        return path.rsplit("/", 1)[-1].removesuffix("School.xml") if path.startswith("MagicSchools/") else ""

    @cache
    def art(self, image: str) -> str:
        """Path in the run folder of a row-shaped PNG for a spell image, or "" if it has none."""
        return self._drawn(image, self._art_dir, self._save_row_art)

    @cache
    def icon(self, image: str) -> str:
        """The same for a small square picture."""
        return self._drawn(image, self._art_dir.with_name("icons"), self._save_icon)

    def _drawn(self, image: str, folder: Path, save) -> str:
        target = folder / f"{Path(image).stem}.png"
        if image and not target.exists():
            try:
                archive, path = self._pictures[image.lower()]
                picture = Image.open(io.BytesIO(bytes(archive[path])))
                target.parent.mkdir(parents=True, exist_ok=True)
                save(picture.convert("RGBA"), target)
            except Exception:
                return ""
        return f"{folder.name}/{target.name}" if image else ""

    def _save_icon(self, picture: Image.Image, target: Path) -> None:
        w, h = picture.size
        inner = picture.crop((int(w * 0.14), int(h * 0.14), int(w * 0.86), int(h * 0.86)))
        inner.resize((64, 64), Image.LANCZOS).save(target)

    def _save_row_art(self, picture: Image.Image, target: Path) -> None:
        width, height = self.ART_SIZE
        # The icon is a disc with a ring; take a band through the middle of it.
        w, h = picture.size
        band = picture.crop((int(w * 0.12), int(h * 0.36), int(w * 0.88), int(h * 0.55)))
        band = band.resize((width, height), Image.LANCZOS)
        fade = Image.new("L", (width, 1))
        fade.putdata([min(255, int(255 * x / (width * 0.45))) for x in range(width)])
        band.putalpha(fade.resize((width, height)))
        band.save(target)
