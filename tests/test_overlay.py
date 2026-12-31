"""Runs the real overlay script outside the game (see overlay_runner.cpp) and checks what it draws."""
import os
import re
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
RUNNER = ROOT / "build" / "Release" / "overlay_runner.exe"
SCRIPT = Path(os.environ.get("OVERLAY_SCRIPT", ROOT / "src" / "overlay" / "deck_tracker.luau"))
DESIGNS = re.findall(r'^add\("(\w+)"', SCRIPT.read_text(encoding="utf-8"), re.M)
SIZES = [(1904, 993), (1280, 720), (800, 600)]
pytestmark = pytest.mark.skipif(not RUNNER.exists(), reason="run build.ps1 first")

KINDS = ["Damage", "Charm", "Jinx", "Ward", "Heal", "Manipulation", "Damage", "AOE"]
WORDS = ["Storm", "Thunder", "Lightning", "Humongofrog", "Queen", "Rusalka's", "Sound of", "Reap the"]
ENDS = ["Shield", "Snake", "Strike", "Calypso", "Wrath", "Musicology", "Whirlwind", "Trap"]


def message(spells, copies=1, drawn=0, costs=None, foes=2, casts=0, extra=(), side=0):
    """What the tracker sends for a made-up deck, with the first ``drawn`` cards drawn."""
    costs = costs or ["0", "1", "2", "3", "4", "5", "6", "7", "8", "9", "10", "X"]
    rows, order = [], []
    for i in range(spells):
        gone = min(copies, max(0, drawn - i * copies))
        order += [str(i + 1)] * gone
        rows.append([costs[i * len(costs) // spells], f"{WORDS[i % 8]} {ENDS[i // 8 % 8]}", ["Storm", "Myth", "Odd"][i % 3],
                     "art/a.png", copies - gone, copies, "2", "cards/1.png" if i % 5 else "", KINDS[i % 8], "icons/a.png"])
    total, left = spells * copies, sum(r[4] for r in rows)
    lines = [["deck", "My Deck", 2, 1], ["round", 3], ["count", 7, left, total], ["pips", 2, 1, 0, "Storm"], ["phase", "planning"]]
    lines += [["card", *r] for r in rows] + [["drawn", *order]]
    if side:
        lines += [["side", side * 2 - 1, side * 2]]
        lines += [["sidecard", 1, f"Treasure {i}", "Myth", "art/a.png", 2 - (i == 0), 2, round(200 / side / 2), "cards/2.png", "Damage",
                   "icons/side.png"] for i in range(side)]
    for _ in range(foes):
        lines += [["foe", "Lost Soul"]] + [["cast", "1", "Pixie", "Life", "art/a.png", 2, "cards/1.png"]] * casts
    return "\n".join("\t".join(map(str, line)) for line in [*lines, *extra])


COUNTER = ("counter", 0.3, 0.42, 0.08, 0.16)
SETTINGS = ("settings", 105 / 800, 461 / 600, 569 / 800, 105 / 600)
WIDE = message(62, drawn=7, extra=[COUNTER])


def frames(tmp_path, text, lines, keep=None):
    """The calls made in each frame, or in the first few. Every frame is checked for mistakes."""
    file = tmp_path / "message.txt"
    file.write_text(text, encoding="utf-8", newline="\n")
    ran = subprocess.run([RUNNER, SCRIPT, file], input="\n".join(lines) + "\n", capture_output=True, text=True, timeout=50, cwd=ROOT)
    assert not re.findall(r"^report\t.*", ran.stdout, re.M)
    parts = re.split(r"^\.\n", ran.stdout, flags=re.M)
    assert len(parts) >= len(lines), ran.stdout[-500:]
    return [[line.split("\t") for line in part.splitlines()] for part in parts[: keep or len(lines)]]


def art(calls):
    """The pieces of the game's own art in a frame."""
    return {Path(call[6]).stem for call in calls if call[0] == "image" and call[6].startswith("book/")}


def texts(calls):
    return [call[6] for call in calls if call[0] == "text"]


def test_there_are_forty_designs():
    assert len(DESIGNS) == len(set(DESIGNS)) == 40


@pytest.mark.parametrize("design", DESIGNS)
def test_every_design_copes_with_every_deck(tmp_path, design):
    decks = {
        "wide": WIDE,
        "very wide": message(80, drawn=3),
        "small": message(10, copies=4, drawn=9),
        "one card": message(1),
        "all drawn": message(30, drawn=30),
        "empty": message(0) if design == "A1" else message(2, drawn=1),
        "odd costs": message(24, costs=["0", "3+1", "7+2", "14", "X", "?"]),
        "long fight": message(40, drawn=7, foes=4, casts=9),
        "side deck": message(62, drawn=7, side=7),
        "wide side deck": message(17, copies=3, drawn=7, side=40),
    }
    for text in decks.values():
        lines = [f"{w} {h} {x} {y} {alt} {design}" for w, h in SIZES for x, y, alt in [(-1, -1, 0), (-1, -1, 1)]]
        # the mouse all over the side the panel is on, in small steps down and large ones across
        lines += [f"800 600 {x} {y} 0 {design}" for x in (140, 170, 300, 500, 600, 680, 740, 790) for y in range(20, 600, 23)]
        shown = frames(tmp_path, text, lines, keep=2 * len(SIZES))
        for size, calls in zip([size for size in SIZES for _ in range(2)], shown):
            assert calls
            for call in calls:
                if call[0] in ("rect", "image"):
                    x, y, w, h = map(float, call[1:5])
                    assert x >= -1 and y >= -1 and x + w <= size[0] + 1 and y + h <= size[1] + 1, (size, call)


@pytest.mark.parametrize("deck", [WIDE, message(10, copies=4, drawn=9)])
def test_every_design_is_made_of_the_games_art(tmp_path, deck):
    plain = {"A9"}  # names with nothing behind them
    shown = frames(tmp_path, deck, [f"800 600 -1 -1 0 {design}" for design in DESIGNS])
    for design, calls in zip(DESIGNS, shown):
        if design not in plain:
            assert {"red_rest_M", "gold_side"} & art(calls), design
        # what is still a plain colour is only shade, or a light over something
        solid = {call[5] for call in calls if call[0] == "rect" and call[5][:6] not in ("000000", "ffffff", "101116", "99999c")}
        assert not {colour for colour in solid if colour.endswith(("ff", "f2"))}, (design, solid)


def test_every_design_works_without_the_games_art(tmp_path, monkeypatch):
    monkeypatch.setenv("NO_BOOK", "1")
    for design, calls in zip(DESIGNS, frames(tmp_path, WIDE, [f"800 600 -1 -1 0 {design}" for design in DESIGNS])):
        assert not art(calls) and (design == "A9" or [call for call in calls if call[0] == "rect"]), design


@pytest.mark.parametrize("design", ["A4", "A8", "B7", "G1", "G4"])
def test_a_wide_deck_is_readable_without_the_mouse(tmp_path, design):
    (calls,) = frames(tmp_path, WIDE, [f"1904 993 -1 -1 0 {design}"])
    names = {f"{a} {b}" for a in WORDS for b in ENDS}
    sizes = [float(call[3]) for call in calls if call[0] == "text" and call[6] in names]
    assert len(sizes) >= 55 and min(sizes) >= 12


BUTTON, IMPORT_BUTTON, OK, NEXT = "390 484", "415 484", "220 560", "300 520"  # BUTTON is alone during a duel
RESTING = ["book/button_rest.png", "book/import_rest.png"]
FONTS = [("font", name, 43, " ".join(["1,20,1"] * 95)) for name in ("fancy", "normal")]
PAGE = [SETTINGS, *FONTS]


def written(calls):
    """All text in a frame as one string, with the game's letters put back together from their pictures."""
    out = []
    for call in calls:
        if call[0] == "text":
            out.append(call[6] + "|")
        elif letter := re.match(r"book/(?:fancy|normal)/(\d+)s?\.png", call[-1]):
            out.append(chr(int(letter[1])))
    return "".join(out)


def test_the_page_opens_picks_and_closes(tmp_path):
    idle = "800 600 -1 -1 0 -"
    closed, opened, picked, after, shut = frames(tmp_path, message(62, drawn=7, extra=PAGE), [
        "800 600 -1 -1 0 A1", f"{idle} {BUTTON}", f"{idle} 200 300", idle, f"{idle} {OK}",
    ])
    # closed: only the button, and only the button takes clicks
    assert [c[0] for c in closed] == ["clicks", "image"] and closed[1][-1] == "book/button_rest.png"
    x, y, w, h = map(float, closed[0][1:])
    assert w < 50 and x + w / 2 == 390 and y < 484 < y + h and y + h <= 510  # above the game's own buttons
    # open: the first group is listed beside a preview, and the page under it cannot be pressed
    assert "DeckTracker" in written(opened) and "Showeverything" in written(opened)
    assert "Twofullcolumns" in written(opened) and "My Deck" in texts(opened)
    assert [c[1:] for c in opened if c[0] == "clicks"] == [["0.00", "86.00", "727.00", "514.00"]]
    chosen = [c[1] for c in picked if c[0] == "design"]
    assert len(chosen) == 1 and chosen[0] in DESIGNS and chosen[0] != "A1"
    assert not [c for c in after if c[0] == "design"]
    assert [c[-1] for c in shut if c[0] == "image"] == ["book/button_rest.png"]


def test_the_games_own_tabs_work_and_close_the_page(tmp_path):
    opened, left = frames(tmp_path, message(12, extra=PAGE), [f"800 600 -1 -1 0 A1 {BUTTON}", "800 600 -1 -1 0 - 210 60"])
    (tabs,) = [list(map(float, c[1:])) for c in opened if c[0] == "passed"]
    assert tabs[0] <= 66 and tabs[0] + tabs[2] >= 709 and tabs[1] <= 40 and tabs[1] + tabs[3] >= 83
    assert [c[-1] for c in left if c[0] == "image"] == ["book/button_rest.png"]


def test_every_design_can_be_picked(tmp_path):
    lines = [f"800 600 -1 -1 0 A1 {BUTTON}"]
    for _ in range(7):
        lines += [f"800 600 -1 -1 0 - 200 {y}" for y in range(250, 440, 10)] + [f"800 600 -1 -1 0 - {NEXT}"]
    calls = frames(tmp_path, message(12, extra=PAGE), lines)
    assert {c[1] for part in calls for c in part if c[0] == "design"} == set(DESIGNS)


@pytest.mark.parametrize("size", [(800, 600), (1904, 993), (1280, 1024)])
def test_the_page_stays_on_the_games_page(tmp_path, size):
    """The game centres its page in wide windows and may draw it smaller."""
    w, h = size
    k = min(w / 800, h / 600) * 0.9  # pixels to one of the page's own
    x, y = (w - 800 * k) / 2, (h - 600 * k) / 2
    place = ("settings", (x + 105 * k) / w, (y + 461 * k) / h, 569 * k / w, 105 * k / h)
    lines = [f"{w} {h} -1 -1 0 {design} " + (f"{x + 390 * k} {y + 484 * k}" if design == "A1" else "") for design in DESIGNS]
    left = [d for d in DESIGNS if d in ("F2",)]  # half of it goes under the left page
    for design, calls in zip(DESIGNS, frames(tmp_path, message(62, drawn=7, extra=[place, *FONTS]), lines)):
        for call in calls:
            if call[0] in ("rect", "image") and design not in left:
                cx, cy, cw, ch = map(float, call[1:5])
                assert cx >= x - 2 and cy >= y - 2 and cx + cw <= x + 727 * k + 1 and cy + ch <= y + 600 * k + 1, (design, call)


def test_the_page_works_without_the_games_art(tmp_path):
    opened, picked = frames(tmp_path, message(12, extra=[SETTINGS]), [f"800 600 -1 -1 0 A1 {BUTTON}", "800 600 -1 -1 0 - 200 300"])
    assert {"Deck Tracker", "Classic", "A9"} <= set(texts(opened))
    assert [c for c in picked if c[0] == "design"]


def test_clicks_are_left_to_the_game_during_a_fight(tmp_path):
    parts = frames(tmp_path, WIDE, [f"800 600 700 200 0 {design} 700 200" for design in DESIGNS])
    assert not [c for part in parts for c in part if c[0] == "clicks"]


def test_a_word_that_is_no_design_means_the_classic_one(tmp_path):
    odd, classic = frames(tmp_path, WIDE, ["800 600 -1 -1 0 nonsense", "800 600 -1 -1 0 A1"])
    assert odd == classic


def test_outside_a_duel_there_is_only_the_settings_button(tmp_path):
    assert frames(tmp_path, message(12, extra=[("idle",)]), ["800 600 700 100 0 A1"]) == [[]]
    (button,) = frames(tmp_path, message(12, extra=[("idle",), SETTINGS]), ["800 600 -1 -1 0 A1"])
    assert [c[-1] for c in button if c[0] == "image"] == RESTING
    (x1, _, w1, _), (x2, _, w2, _) = [list(map(float, c[1:])) for c in button if c[0] == "clicks"]
    assert x1 + w1 < x2 and (x1 + x2 + w2) / 2 == 390  # side by side, around the middle


MINE, PASTED = "Wiz1" + "Mine" * 12, "Wiz1" + "Abcd" * 150


def slots(count, part="main", have=2):
    return [("slot", part, i % 12, f"{WORDS[i % 8]} {ENDS[i // 8 % 8]}", ["Storm", "Myth", "Odd"][i % 3], 2, have,
             "cards/1.png" if i % 5 else "", KINDS[i % 8], "icons/a.png") for i in range(count)]


def test_three_buttons_would_have_the_middle_one_in_the_centre(tmp_path, monkeypatch):
    script = SCRIPT.read_text(encoding="utf-8")
    third = ', { id = "design", art = "button", name = "Third" } }\nlocal BUTTONS'
    changed = tmp_path / "three.luau"
    changed.write_text(re.sub(r" }\nlocal BUTTONS", lambda _: third, script, count=1), encoding="utf-8")
    monkeypatch.setitem(globals(), "SCRIPT", changed)
    (calls,) = frames(tmp_path, message(12, extra=[*PAGE, ("idle",)]), ["800 600 -1 -1 0 A1"])
    assert [float(c[1]) + float(c[3]) / 2 for c in calls if c[0] == "clicks"] == [340, 390, 440]


def test_the_import_page_copies_pastes_and_imports(tmp_path):
    idle = "800 600 -1 -1 0 -"
    mine = [*PAGE, ("idle",), ("code", MINE, "Starter Deck"), *slots(5)]
    opened, copied, pasted, early, shut = frames(tmp_path, message(12, extra=mine), [
        f"{idle} {IMPORT_BUTTON}", f"{idle} 287 228", f"{idle} 155 228", f"{idle} 220 524", f"{idle} {OK}"])
    assert "ImportDeck" in written(opened) and MINE[:20] in written(opened) and "StarterDeck" in written(opened)
    assert [c[1:] for c in opened if c[0] == "clicks"] == [["0.00", "86.00", "727.00", "514.00"]]
    assert [c for c in copied if c[0] == "copy"] == [["copy", MINE]] and "Copied." in written(copied)
    assert ["paste"] in pasted and ["import"] not in early  # nothing to import yet
    assert [c[-1] for c in shut if c[0] == "image"] == RESTING

    ready = [*mine[:-5], ("desk", "ready", ""), ("pasted", PASTED), *slots(3), *slots(2, "side", have=0), *slots(1, "gear")]
    _, imported = frames(tmp_path, message(12, extra=ready), [f"{idle} {IMPORT_BUTTON}", f"{idle} 220 524"])
    assert ["import"] in imported
    assert {"Deck  6", "Side Deck  0/4", "Item Cards  2", "0/2", "x2"} <= set(texts(imported))

    busy = [("desk", "busy", "Importing...") if line[0] == "desk" else line for line in ready]
    _, refused = frames(tmp_path, message(12, extra=busy), [f"{idle} {IMPORT_BUTTON}", f"{idle} 220 524"])
    assert ["import"] not in refused


def test_there_is_no_importing_during_a_duel(tmp_path):
    fighting = [*PAGE, ("code", MINE, "Starter Deck"), ("desk", "ready", ""), ("pasted", PASTED), *slots(3)]
    lines = [f"800 600 -1 -1 0 A1 {x} 484" for x in (440, 415)] + ["800 600 -1 -1 0 - 220 524"]
    for calls in frames(tmp_path, message(12, extra=fighting), lines):
        assert not any("import" in c[-1] or c == ["import"] for c in calls) and "Import" not in written(calls)


@pytest.mark.parametrize("count", [0, 1, 23, 24, 25, 64, 120])
@pytest.mark.parametrize("books", [True, False])
def test_every_deck_fits_on_the_import_page(tmp_path, monkeypatch, count, books):
    if not books:
        monkeypatch.setenv("NO_BOOK", "1")
    extra = [*PAGE, ("idle",), ("pasted", PASTED), ("desk", "partly", "The game did not accept " + ", ".join(["1 Fire Cat"] * 5) + "."),
             *slots(count), *slots(count // 4, "side"), *slots(count // 8, "gear")]
    lines = [f"800 600 -1 -1 0 A1 {IMPORT_BUTTON}"] + [f"800 600 450 {y} 0 -" for y in range(130, 580, 15)]
    for calls in frames(tmp_path, message(12, extra=extra), lines):
        for call in calls:
            if call[0] in ("rect", "image"):
                x, y, w, h = map(float, call[1:5])
                assert x >= 0 and y >= -2 and x + w <= 728 and y + h <= 600, call
    # every card is named
    assert sum(t.endswith("x2") for t in texts(calls)) == count + count // 4 + count // 8


def test_a_spell_without_a_picture_still_shows_a_card(tmp_path):
    calls = frames(tmp_path, message(30), ["800 600 740 97 0 A1", "800 600 740 109 0 A1"])
    with_picture = [any(c[-1] == "cards/1.png" for c in part) for part in calls]
    plain = [any("blank" in c[-1] for c in part) for part in calls]
    assert sorted(with_picture) == [False, True] and plain == [not shown for shown in with_picture]
    foe = [*message(4, foes=0).split("\n"), "foe\tMalistaire", "cast\t7\tHeqet\tStorm\tart/a.png\t1\t\tDamage\ticons/a.png"]
    (calls,) = frames(tmp_path, "\n".join(foe), ["800 600 60 97 0 A1"])
    assert {"blank_Storm", "emblem_Storm", "job_Attacks"} <= art(calls) and texts(calls).count("Heqet") == 2


# The game's planning screen, measured in an 800 by 600 window. It keeps its size in proportion to the height
# and stays in the middle. With seven cards in hand it is at its widest, and wider still under the mouse.
HAND, HAND_TOP, BUTTONS_BOTTOM, PORTRAITS, GLOBE = 267, 144, 406, 478, 462


def solid(calls, k):
    """The boxes drawn, but not what is over the game's own deck, which one design marks."""
    for call in calls:
        if call[0] in ("rect", "image"):
            x, y, w, h = (float(v) / k for v in call[1:5])
            if w > 0 and h > 0:
                yield x, y, x + w, y + h


def hand_at(width, height, reach):
    k = height / 600
    return ("counter", (width / 2 - reach * k) / width, 0.42, 64 * k / width, 0.16)


@pytest.mark.parametrize("size", [*SIZES, (1024, 768), (1280, 1024)])
@pytest.mark.parametrize("deck", [dict(spells=62, drawn=7), dict(spells=62), dict(spells=34, copies=2, drawn=9), dict(spells=17, copies=3, drawn=5), dict(spells=5), dict(spells=62, drawn=7, side=5), dict(spells=62, side=20), dict(spells=17, copies=3, side=2)], ids=str)
def test_no_design_covers_the_planning_screen(tmp_path, size, deck):
    w, h = size
    k, middle = h / 600, w / h * 300
    text = message(**deck, casts=5, extra=[hand_at(w, h, HAND)])
    wrong = {}
    for design, calls in zip(DESIGNS, frames(tmp_path, text, [f"{w} {h} -1 -1 0 {design}" for design in DESIGNS])):
        for x1, y1, x2, y2 in solid(calls, k):
            if design == "F4" and x1 >= middle - HAND - 1 and x2 <= middle - HAND + 65:
                continue
            in_hand = x2 > middle - HAND + 1 and x1 < middle + HAND - 1 and y2 > HAND_TOP and y1 < BUTTONS_BOTTOM
            on_plates = y2 > (PORTRAITS if x1 > 140 else GLOBE)
            on_buttons = x2 > 2 * middle - 64 and y1 < 57
            if in_hand or on_plates or on_buttons:
                wrong.setdefault(design, (in_hand, on_plates, on_buttons, [round(v) for v in (x1, y1, x2, y2)]))
    assert not wrong


@pytest.mark.parametrize("size", [(800, 600), (1904, 993)])
def test_panels_step_aside_for_a_spread_hand(tmp_path, size):
    w, h = size
    k, middle, reach = h / 600, w / h * 300, 325
    text = message(62, drawn=7, casts=9, foes=3, extra=[hand_at(w, h, reach)])
    lines = [f"{w} {h} -1 -1 0 {design}" for design in DESIGNS for _ in range(30)]
    shown = frames(tmp_path, text, lines)
    for i, design in enumerate(DESIGNS):
        if design == "F4":
            continue
        for x1, y1, x2, y2 in solid(shown[i * 30 + 29], k):
            assert x2 <= middle - reach + 1 or x1 >= middle + reach - 1 or y2 < 205 or y1 >= BUTTONS_BOTTOM, design


@pytest.mark.parametrize("deck", [dict(spells=62, drawn=7), dict(spells=17, copies=3), dict(spells=5)], ids=str)
@pytest.mark.parametrize("side", [2, 12])
def test_every_design_shows_the_side_deck_and_its_odds(tmp_path, deck, side):
    shown = frames(tmp_path, message(**deck, side=side), [f"800 600 -1 -1 0 {design}" for design in DESIGNS])
    for design, calls in zip(DESIGNS, shown):
        said = texts(calls)
        assert f"Side deck {side * 2 - 1}/{side * 2}" in said and said.count(f"{round(100 / side)}%") >= side, design
        tiles = [i for i, call in enumerate(calls) if call[0] == "image" and call[6] == "icons/side.png"]
        assert len(tiles) == side, design
        # it does not cover anything the design wrote
        at = said.index(f"Side deck {side * 2 - 1}/{side * 2}")
        head = [call for call in calls if call[0] == "text"][at]
        left, top = min(float(calls[i][1]) for i in tiles) - 2, float(head[2]) - 3
        for call in calls[: tiles[0]]:
            if call[0] == "text":
                x, y, size = map(float, call[1:4])
                assert x < left or y + size * 0.8 <= top or y >= 480, (design, call)


def test_pointing_at_a_treasure_card_names_it(tmp_path):
    text = message(17, copies=3, side=3)
    (calls,) = frames(tmp_path, text, ["800 600 -1 -1 0 B4"])
    tile = next(call for call in calls if call[0] == "image" and call[6] == "icons/side.png")
    (calls,) = frames(tmp_path, text, [f"800 600 {float(tile[1]) + 5} {float(tile[2]) + 5} 0 B4"])
    assert "Treasure 0  1/2  33%" in texts(calls)
    assert [call for call in calls if call[0] == "image" and call[6] == "cards/2.png"]


def test_a_used_up_side_deck_is_one_line(tmp_path):
    text = message(17, extra=[("side", 0, 2), ("sidecard", 1, "Hex", "Myth", "art/a.png", 0, 2, 0, "", "Ward", "icons/side.png")])
    (calls,) = frames(tmp_path, text, ["800 600 -1 -1 0 A1"])
    assert "Side deck 0/2" in texts(calls) and not [call for call in calls if call[-1] == "icons/side.png"]


def test_a_whole_card_is_shown_above_the_hand(tmp_path):
    (calls,) = frames(tmp_path, message(30, extra=[hand_at(800, 600, HAND)]), ["800 600 740 440 0 A1"])
    (card,) = [call for call in calls if call[0] == "image" and call[6] == "cards/1.png"]
    assert float(card[2]) + float(card[4]) <= 252


@pytest.mark.parametrize("design", ["A5", "B1", "B4", "F1"])
def test_a_spent_card_is_dimmed_but_still_recognisable(tmp_path, design):
    (calls,) = frames(tmp_path, message(12, drawn=4), [f"800 600 -1 -1 0 {design}"])
    tints = [call[5] for call in calls if call[0] == "image" and call[6] == "icons/a.png"]
    spent = [tint for tint in tints if tint != "ffffffff"]
    assert len(tints) == 12 and len(spent) == 4
    assert all(tint.endswith("ff") and 0x70 <= int(tint[:2], 16) <= 0xA0 for tint in spent)
