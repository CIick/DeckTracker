"""The game's own textures and fonts for the deck panels and the design page, saved where the overlay can load them."""

from __future__ import annotations

import io
import xml.etree.ElementTree as ET
from pathlib import Path

from katsuba import wad
from PIL import Image

# Raise this when the pictures change, so that they are made again.
VERSION = "2"
LETTERS = range(32, 127)
FONTS = {"fancy": "WizardFancy", "normal": "WizardNormal"}
# Four pictures in one texture: at rest, pointed at, pressed, switched off
STATES = ("rest", "over", "down", "off")
SCHOOLS = ("Fire", "Ice", "Storm", "Myth", "Life", "Death", "Balance", "Star", "Sun", "Moon", "Shadow")
# What a spell does, by the picture the game puts on its card
JOBS = {"Attacks": "Damage", "Blades": "Charm", "Traps": "Jinx", "Shields": "Ward", "Heals": "Heal", "Utility": "Manipulation"}
PLATES = {"blue": "Button_Blue01", "black": "Button_Text01"}


class _Textures:
    def __init__(self, game_data: Path):
        self._places = {
            path.lower(): (archive, path)
            for archive in (wad.Archive.mmap(str(game_data / name)) for name in ("_Shared-WorldData.wad", "Root.wad"))
            for folder in ("GUI/*", "Fonts/*")
            for path in archive.iter_glob(folder)
        }

    def data(self, path: str) -> bytes:
        archive, name = self._places[path.lower()]
        return bytes(archive[name])

    def picture(self, path: str) -> Image.Image:
        return Image.open(io.BytesIO(self.data(path))).convert("RGBA")


def prepare(game_data: Path, folder: Path) -> list[tuple[str, str, str]]:
    """Make the pictures if they are not there yet. Returns each font's name, line height and letter widths."""
    done = folder / f"fonts-{VERSION}.txt"  # written last
    if not done.exists():
        folder.mkdir(parents=True, exist_ok=True)
        textures = _Textures(game_data)
        _pictures(textures, folder)
        _panels(textures, folder)
        lines = ["\t".join(_font(textures, name, file, folder / name)) for name, file in FONTS.items()]
        done.write_text("\n".join(lines), encoding="utf-8")
    return [tuple(line.split("\t")) for line in done.read_text(encoding="utf-8").splitlines()]


def _pictures(textures: _Textures, folder: Path) -> None:
    realms = textures.picture("GUI/Backgrounds/Background_Options_Realm.dds")
    w, h = realms.size
    realms.crop((0, 0, w // 2, h)).save(folder / "left.png")
    # The right page is kept free for the preview: the same paper without the second list.
    paper = textures.picture("GUI/Deck_Background.dds").crop((254, 100, 458, 486))
    paper.resize((w - w // 2, h), Image.LANCZOS).save(folder / "right.png")
    textures.picture("GUI/QuestPage/Art_Scroll01.dds").save(folder / "scroll.png")

    plates = textures.picture("GUI/Buttons/Button_Red01.dds")
    marks = textures.picture("GUI/Buttons/Button_Text_List.dds")
    arrows = textures.picture("GUI/Buttons/Button_Arrow01.dds")
    for i, state in enumerate(STATES):
        plates.crop((0, i * 32, 128, i * 32 + 32)).save(folder / f"plate_{state}.png")
        x, y = i % 2 * 16, i // 2 * 16
        marks.crop((x, y, x + 16, y + 16)).save(folder / f"mark_{state}.png")
        for row, way in enumerate(("left", "right")):
            arrows.crop((i * 64, row * 64, i * 64 + 64, row * 64 + 64)).save(folder / f"arrow_{way}_{state}.png")

    cards = textures.picture("GUI/Icons/Add-Card-to-Deck.dds")
    cards = cards.crop(cards.getbbox())
    cards.thumbnail((40, 40), Image.LANCZOS)
    for state, blank in zip(STATES, _blank_buttons(textures)):
        blank.alpha_composite(cards, ((64 - cards.width) // 2, (64 - cards.height) // 2))
        blank.save(folder / f"button_{state}.png")

    for part in ("TL", "T", "TR", "L", "C", "R", "BL", "B", "BR"):
        textures.picture(f"GUI/Tooltip/bubble_{part}.png").save(folder / f"tip_{part}.png")


def _panels(textures: _Textures, folder: Path) -> None:
    """What the deck panels are made of."""
    # The game's text font, which the overlay writes with
    (folder / "text.ttf").write_bytes(textures.data("Fonts/comicbd.ttf"))
    # The dark leather of its lists, as a row and as a sheet
    leather = textures.picture("GUI/Backgrounds/Background_Options_Realm.dds").crop((30, 132, 226, 402))
    leather.save(folder / "leather.png")
    leather.crop((0, 60, 196, 86)).save(folder / "leather_row.png")
    textures.picture("GUI/DeckConfig/Background_Deck.dds").save(folder / "deck.png")

    # Plates in three parts, so that the ends keep their shape at any width
    sheets = {name: textures.picture(f"GUI/Buttons/{file}.dds").crop((0, 0, 256, 32)) for name, file in PLATES.items()}
    red = textures.picture("GUI/Buttons/Button_Red01.dds")
    sheets |= {f"red_{state}": red.crop((0, i * 32, 128, i * 32 + 32)) for i, state in enumerate(STATES)}
    for name, sheet in sheets.items():
        w = sheet.width
        for part, box in (("L", (0, 0, 8, 32)), ("M", (8, 0, w - 8, 32)), ("R", (w - 8, 0, w, 32))):
            sheet.crop(box).save(folder / f"{name}_{part}.png")
    frame = textures.picture("GUI/Backgrounds/Background_Frame.dds")
    frame.crop((0, 8, 4, 24)).save(folder / "gold_side.png")
    frame.crop((8, 0, 24, 4)).save(folder / "gold_top.png")

    # Each school's colour is the cloth at the top of its cards.
    for school in SCHOOLS:
        cloth = textures.picture(f"GUI/Cards/School_{school}_Blnk.dds").crop((84, 6, 114, 24))
        cloth.save(folder / f"cloth_{school}.png")
        emblem = textures.picture(f"GUI/Schools/Button_{school}.dds")
        half = emblem.width // 2
        for name, corner in (("emblem", (0, 0)), ("spent", (half, half))):
            one = emblem.crop((*corner, corner[0] + half, corner[1] + half))
            one.resize((32, 32), Image.LANCZOS).save(folder / f"{name}_{school}.png")
    plain = textures.picture("GUI/Cards/School_BW_Blnk.dds").crop((84, 6, 114, 24)).convert("LA")
    # Lightened, as it is only drawn tinted
    light, cover = plain.split()
    Image.merge("LA", (light.point(lambda v: min(255, v * 5 // 2)), cover)).convert("RGBA").save(folder / "cloth.png")
    for job, file in JOBS.items():
        textures.picture(f"GUI/Icons/Type_{file}.dds").save(folder / f"job_{job}.png")


def _blank_buttons(textures: _Textures) -> list[Image.Image]:
    """The settings page's round buttons without a picture: what most of them have in common."""
    names = ("Video", "Sound", "Privacy", "Realms", "Credits", "Keybind", "Gameplay01")
    sheets = [textures.picture(f"GUI/Buttons/Button_Options_{name}.dds") for name in names]
    middle = []
    for band in range(4):
        pixels = zip(*(sheet.getchannel(band).tobytes() for sheet in sheets))
        middle.append(Image.frombytes("L", sheets[0].size, bytes(sorted(p)[len(p) // 2] for p in pixels)))
    sheet = Image.merge("RGBA", middle)
    return [sheet.crop((i % 2 * 64, i // 2 * 64, i % 2 * 64 + 64, i // 2 * 64 + 64)) for i in range(4)]


def _font(textures: _Textures, name: str, file: str, folder: Path) -> tuple[str, str, str]:
    """Save each letter as a white picture, in two sizes. A letter's widths are: space before, ink, space after."""
    folder.mkdir(exist_ok=True)
    font = ET.fromstring(textures.data(f"Fonts/{file}.xml"))
    pages = []
    for page in font.iter("Page"):
        size = int(page.get("Width")), int(page.get("Height"))
        # one byte of cover per pixel, after a header
        pages.append(Image.frombytes("L", size, textures.data(f"Fonts/{page.get('FileName')}")[128:128 + size[0] * size[1]]))
    letters = {int(glyph.get("ID")): glyph for glyph in font.iter("Glyph")}
    height, widths = 0, []
    for code in LETTERS:
        glyph = letters[code]
        box = [int(glyph.get(side)) for side in ("Left", "Top", "Right", "Bottom")]
        cover = pages[int(glyph.get("Page"))].crop(box)
        height = cover.height
        white = Image.new("RGBA", cover.size, "white")
        white.putalpha(cover)
        white.save(folder / f"{code}.png")
        # The overlay's textures have no smaller versions, which small text needs to look smooth.
        white.resize((max(1, round(cover.width / 2)), round(height / 2)), Image.LANCZOS).save(folder / f"{code}s.png")
        before, after = int(glyph.get("A")) - 1, int(glyph.get("C")) - 1  # the picture has an empty pixel on each side
        widths.append(f"{before},{cover.width},{after}")
    return name, str(height), " ".join(widths)
