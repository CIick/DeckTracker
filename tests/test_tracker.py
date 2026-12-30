from types import SimpleNamespace

import pytest

from tracker.model import (
    ACTION_DONE, MISS, START_CAST, CastLog, DeckState, DuelState, Event, Fighter,
    Fighters, HandCard, Pips, draw_chance,
)
from tracker.store import Store, fingerprint
from tracker.view import place, render

CAT, BLADE, PIXIE, WAND = 1, 2, 3, 4


def deck():
    return DeckState({CAT: 3, BLADE: 3, PIXIE: 3, WAND: 8})


def hand(*cards):
    return [HandCard(i, t) for i, t in cards]


# --- deck counting

def test_nothing_drawn_leaves_the_whole_deck():
    assert (deck().left, deck().total, deck().hand_size) == (17, 17, 0)


def test_drawn_cards_leave_the_deck_once():
    d = deck()
    for _ in range(5):  # polled many times per round
        d.see_hand(hand((10, CAT), (11, CAT), (12, PIXIE)))
    assert d.copies()[CAT] == (1, 3)
    assert d.copies()[PIXIE] == (2, 3)
    assert (d.left, d.total, d.hand_size) == (14, 17, 3)


def test_a_played_or_discarded_card_does_not_go_back():
    d = deck()
    d.see_hand(hand((10, CAT), (11, CAT)))
    d.see_hand(hand((11, CAT)))
    assert d.copies()[CAT] == (1, 3)
    assert d.hand_size == 1


def test_a_spell_runs_out():
    d = deck()
    d.see_hand(hand((10, CAT), (11, CAT), (12, CAT)))
    assert d.copies()[CAT] == (0, 3)


def test_side_deck_cards_do_not_come_out_of_the_main_deck():
    d = deck()
    d.see_hand([HandCard(10, CAT), HandCard(90, CAT, from_side_deck=True)])
    assert d.copies()[CAT] == (2, 3)
    assert d.hand_size == 2


def test_enchanting_a_card_does_not_count_as_another_draw():
    d = deck()
    d.see_hand(hand((10, CAT)))
    d.see_hand(hand((10, 999)))
    assert d.left == 16 and 999 not in d.copies()


def test_fizzled_card_returns_and_can_be_drawn_again():
    d = deck()
    d.see_hand(hand((10, CAT)))
    d.see_hand([])
    d.return_card(10)
    assert d.left == 17
    d.see_hand(hand((10, CAT)))
    assert d.left == 16


def test_reshuffle_returns_everything_but_the_hand():
    d = deck()
    d.see_hand(hand((10, CAT), (11, PIXIE)))
    d.see_hand(hand((11, PIXIE)))
    d.reshuffle()
    assert (d.copies()[CAT], d.copies()[PIXIE], d.left) == ((3, 3), (2, 3), 16)


def test_a_card_missing_from_the_deck_list_is_added():
    d = deck()
    d.see_hand(hand((10, 77)))
    assert d.copies()[77] == (0, 1)
    assert (d.left, d.total) == (17, 18)


# --- draw chance

@pytest.mark.parametrize("copies, left, chance", [(3, 17, 3 / 17), (0, 10, 0), (4, 4, 1), (0, 0, 0)])
def test_draw_chance(copies, left, chance):
    assert draw_chance(copies, left) == pytest.approx(chance)


def test_draw_chances_add_up_to_one():
    d = deck()
    d.see_hand(hand((10, CAT), (11, WAND), (12, WAND)))
    assert sum(draw_chance(n, d.left) for n, _ in d.copies().values()) == pytest.approx(1)


# --- opponents' casts

def cast(who, spell, card, at):
    return [Event(START_CAST, who, spell, at), Event(ACTION_DONE, who, card, at + 1)]


def test_casts_are_counted_once_across_polls_and_rounds():
    log = CastLog()
    log.planning([])
    first = cast(0, CAT, 50, 100)
    log.playing(first[:1])
    log.playing(first)
    log.playing(first)
    # the next round begins while the old events are still there
    log.planning(first)
    log.playing(first)
    assert log.casts[0] == {CAT: 1}
    second = cast(0, CAT, 51, 200) + cast(1, PIXIE, 60, 210)
    log.playing(second)
    assert log.casts == {0: {CAT: 2}, 1: {PIXIE: 1}}


def test_new_events_are_reported_once():
    log = CastLog()
    events = [Event(START_CAST, 4, CAT, 1), Event(MISS, 4, CAT, 2)]
    assert log.playing(events) == events
    assert log.playing(events) == []


# --- result and record

ME = Fighter(4, "Me", 100, True)


def test_won_only_when_every_opponent_is_down():
    fighters = Fighters()
    fighters.see([ME])
    assert not fighters.won
    fighters.see([ME, Fighter(0, "A", 0, False), Fighter(1, "B", 5, False)])
    assert not fighters.won
    fighters.see([ME, Fighter(0, "A", 0, False), Fighter(1, "B", 0, False)])
    assert fighters.won


def test_a_defeated_opponent_dropped_from_the_list_counts_as_down():
    # seen live: the victory phase lists only my side
    fighters = Fighters()
    fighters.see([ME, Fighter(0, "Lost Soul", 55, False)])
    fighters.see([ME, Fighter(0, "Lost Soul", 0, False)])
    fighters.see([ME])
    assert fighters.won is True
    assert [f.name for f in fighters.foes] == ["Lost Soul"]


def test_living_opponents_vanishing_is_not_a_result():
    # seen live: rejoining a duel after a disconnect, just as it is torn down
    fighters = Fighters()
    fighters.see([ME, Fighter(0, "Lost Soul", 55, False)])
    fighters.see([ME])
    assert fighters.won is None


def test_dying_is_a_loss():
    fighters = Fighters()
    fighters.see([Fighter(4, "Me", 0, True), Fighter(0, "Lost Soul", 55, False)])
    assert fighters.won is False


def test_record_survives_a_restart_and_is_per_deck(tmp_path):
    store = Store(tmp_path / "t.db")
    one, two = store.deck_id("One", {CAT: 3}), store.deck_id("Two", {CAT: 2})
    store.add_result(one, 4, True)
    store.add_result(one, 7, False)
    store.add_result(two, 2, True)
    store.close()
    store = Store(tmp_path / "t.db")
    assert store.deck_id("One", {CAT: 3}) == one
    assert (store.record(one), store.record(two)) == ((1, 1), (1, 0))


def test_fingerprint_ignores_order_but_not_copies():
    assert fingerprint({1: 2, 3: 4}) == fingerprint({3: 4, 1: 2})
    assert fingerprint({1: 2}) != fingerprint({1: 3})


# --- message sent to the overlay

def test_render_merges_lookalikes_and_lists_opponents():
    names = {CAT: "Fire Cat", BLADE: "Blade", PIXIE: "Pixie", WAND: "Fire Cat"}
    spells = SimpleNamespace(
        spell=lambda t: SimpleNamespace(template_id=t, name=names[t], cost="1", sort_cost=1, school="Fire", image="x", kind="Damage"),
        art=lambda image: "x.png",
        icon=lambda image: "icon.png",
    )
    pictures = SimpleNamespace(file=lambda spell, gear: f"{spell.template_id}{'g' if gear else ''}.png" if spell.template_id != PIXIE else "")
    duel = DuelState(deck(), 1, "My Deck", frozenset({WAND}), round=3, pips=Pips(2, 1, 0, "Fire"))
    duel.deck.see_hand(hand((10, CAT)))
    duel.fighters.see([ME, Fighter(0, "Lost Soul", 55, False)])
    duel.log.playing(cast(0, PIXIE, 50, 1))
    lines = render(duel, (2, 1), spells, pictures).split("\n")
    assert lines[:5] == ["deck\tMy Deck\t2\t1", "round\t3", "count\t1\t16\t17", "pips\t2\t1\t0\tFire", "phase\tplanning"]
    assert f"card\t1\tFire Cat\tFire\tx.png\t10\t11\t62\t{CAT}.png|{WAND}g.png\tDamage\ticon.png" in lines
    assert "drawn\t2" in lines  # the second row, Fire Cat
    assert lines[-2:] == ["foe\tLost Soul", "cast\t1\tPixie\tFire\tx.png\t1\t"]


def test_waiting_for_a_window_stops_when_the_game_has_closed():
    import asyncio, subprocess, sys
    from tracker import launch

    gone = subprocess.Popen([sys.executable, "-c", ""])
    gone.wait()
    with pytest.raises(ProcessLookupError):
        asyncio.run(launch.attach(gone.pid, timeout=5))


def test_card_pictures_are_drawn_once_and_failures_are_not_retried(tmp_path):
    import asyncio, sys
    from tracker.cards import CardPictures
    from tracker.catalog import SpellInfo

    (tmp_path / "Root.wad").touch()
    # stands in for wiz-render: "draws" every label except the one for template 2
    fake = tmp_path / "render.cmd"
    (tmp_path / "render.py").write_text(
        "import sys, re, pathlib\n"
        "out = pathlib.Path(sys.argv[sys.argv.index('--out') + 1])\n"
        "runs = pathlib.Path(__file__).with_name('runs.txt')\n"
        "listing = open(sys.argv[sys.argv.index('--list') + 1]).read()\n"
        "runs.open('a').write(listing + '\\n')\n"
        "for label in re.findall(r'label=(\\S+)', listing):\n"
        "    if label != '2': (out / f'{label}.png').write_bytes(b'x')\n"
    )
    fake.write_text(f'@"{sys.executable}" "%~dp0render.py" %*\n')
    pictures = CardPictures(fake, tmp_path, tmp_path / "types.json", tmp_path / "run")
    good = SpellInfo(1, "A", "1", 1, "Fire", "a", treasure=True)
    bad = SpellInfo(2, "B", "1", 1, "Fire", "b")

    async def scenario():
        for _ in range(2):
            pictures.file(good, True), pictures.file(bad, False)
            pictures.draw_missing()
            await pictures._task

    asyncio.run(scenario())
    assert pictures.file(good, True).endswith("/1_item_treasure.png")
    assert (tmp_path / "run" / pictures.file(good, True)).exists()
    assert pictures.file(bad, False) == ""
    assert (tmp_path / "runs.txt").read_text().count("label=") == 2


# --- the tracking loop, fed recorded snapshots

def test_loop_records_each_duel_once_even_when_the_game_reuses_ids(tmp_path):
    from tracker.app import DuelPhase, HIDE, Tracker
    from tracker.reader import Snapshot

    class Reader:
        in_world = False

        async def deck(self):
            return "Deck", {CAT: 3}, {WAND: 1}

        async def snapshot(self):
            return next(feed)

    foe = Fighter(0, "Lost Soul", 55, False)

    def snap(phase, fighters, cards=()):
        return Snapshot(phase, 1, hand(*cards), fighters, 4, [])

    one_duel = [
        snap(DuelPhase.planning, [ME, foe], [(1, CAT)]),
        snap(DuelPhase.execution, [ME, Fighter(0, "Lost Soul", 0, False)], [(1, CAT)]),
        snap(DuelPhase.victory, [ME]),
        snap(DuelPhase.victory, [ME]),
        snap(DuelPhase.ended, [ME]),
        None,
    ]
    feed = iter(one_duel * 2)
    tracker = Tracker.__new__(Tracker)
    tracker.reader, tracker.store = Reader(), Store(tmp_path / "t.db")
    tracker.duel, tracker._seen, tracker.say = None, 0.0, lambda text: None
    sent = []
    tracker.overlay = SimpleNamespace(send=sent.append)
    tracker.catalog = SimpleNamespace(
        spell=lambda t: SimpleNamespace(template_id=t, name=str(t), cost="1", sort_cost=1, school="", image="", kind=""),
        art=lambda image: "",
        icon=lambda image: "",
    )
    tracker._windows_at, tracker._places, tracker._settings_open, tracker._preview = 0.0, [], False, None
    tracker.cards = SimpleNamespace(file=lambda spell, gear: "", draw_missing=lambda: None)
    import asyncio

    for index in range(len(one_duel) * 2):
        asyncio.run(tracker.step())
        if index % 6 == 0:
            assert "count\t1\t3\t4" in sent[-1]
        if index % 6 >= 2:
            assert sent[-1] == HIDE
    assert tracker.store.record(1) == (2, 0)


def test_the_settings_page_shows_my_deck_outside_a_duel_and_hides_it_when_closed(tmp_path, monkeypatch):
    import asyncio
    from tracker import app

    monkeypatch.setattr(app, "WINDOWS_SECONDS", 0)
    page = iter([None, (0, 0, 1, 1), (0, 0, 1, 1), None])

    class Windows:
        async def box(self, *path):
            assert path == app.SETTINGS  # outside a duel nothing else is looked for
            return next(page)

        async def exists(self, *path):
            return True

    class Reader:
        in_world, windows = True, Windows()

        async def deck(self):
            return "Deck", {CAT: 3}, {WAND: 1}

        async def snapshot(self):
            return None

    tracker = app.Tracker.__new__(app.Tracker)
    tracker.reader, tracker.store = Reader(), Store(tmp_path / "t.db")
    tracker.duel, tracker._seen, tracker._windows_at, tracker._preview = None, 0.0, 0.0, None
    tracker._fonts = ["font\tfancy\t43\t1,2,1"]
    sent = []
    tracker.overlay = SimpleNamespace(send=sent.append)
    tracker.catalog = SimpleNamespace(
        spell=lambda t: SimpleNamespace(template_id=t, name=str(t), cost="1", sort_cost=1, school="", image="", kind=""),
        art=lambda image: "",
        icon=lambda image: "",
    )
    tracker.cards = SimpleNamespace(file=lambda spell, gear: "", draw_missing=lambda: None)
    for _ in range(4):
        asyncio.run(tracker.step())
    assert sent[0] == sent[3] == app.HIDE
    assert "count\t0\t4\t4" in sent[1] and sent[1].endswith(place("settings", (0, 0, 1, 1)) + "\nfont\tfancy\t43\t1,2,1")
    assert sent[1] == sent[2]


def test_logging_out_of_a_duel_hides_it_though_the_game_keeps_it_in_memory(tmp_path, monkeypatch):
    import asyncio
    from tracker import app
    from tracker.reader import Snapshot

    now = [100.0]
    monkeypatch.setattr(app.time, "monotonic", lambda: now[0])
    world = {"open": True}

    class Windows:
        async def exists(self, *path):
            assert path == app.WORLD
            if world["open"] is None:
                raise LookupError("being rebuilt")
            return world["open"]

        async def box(self, *path):
            return None

    class Reader:
        in_world, windows = True, Windows()

        async def deck(self):
            return "Deck", {CAT: 3}, {}

        async def snapshot(self):  # the same duel for ever
            return Snapshot(app.DuelPhase.planning, 1, hand((1, CAT)), [ME, Fighter(0, "Lost Soul", 55, False)], 4, [])

    tracker = app.Tracker.__new__(app.Tracker)
    tracker.reader, tracker.store = Reader(), Store(tmp_path / "t.db")
    tracker.duel, tracker._seen, tracker._windows_at, tracker._preview = None, 0.0, 0.0, None
    tracker._fonts, tracker.say = [], lambda text: None
    sent = []
    tracker.overlay = SimpleNamespace(send=sent.append)
    tracker.catalog = SimpleNamespace(
        spell=lambda t: SimpleNamespace(template_id=t, name=str(t), cost="1", sort_cost=1, school="", image="", kind=""),
        art=lambda image: "",
        icon=lambda image: "",
    )
    tracker.cards = SimpleNamespace(file=lambda spell, gear: "", draw_missing=lambda: None)

    def after(seconds, is_open):
        world["open"] = is_open
        for _ in range(int(seconds / 0.5)):
            now[0] += 0.5
            asyncio.run(tracker.step())
        return sent[-1]

    assert "count\t1\t2\t3" in after(1, True)
    assert after(5, None) != app.HIDE  # a failed look at the windows is not a logout
    assert after(1, False) != app.HIDE  # nor is a blink
    assert after(1, True) != app.HIDE
    assert after(3, False) == app.HIDE
    assert after(5, None) == app.HIDE
    assert after(5, False) == app.HIDE  # and the leftover does not start it again
    assert tracker.store.record(1) == (0, 0)
    assert "count\t1\t2\t3" in after(1, True)  # back in, with the duel still on


def test_a_window_is_placed_through_its_parents_and_only_while_all_are_visible():
    import asyncio
    from tracker.windows import Windows

    class Window:
        def __init__(self, name, x, y, width, height, *inside, visible=True):
            self.area = SimpleNamespace(x1=x, y1=y, x2=x + width, y2=y + height)
            self._name, self._inside, self.visible = name, inside, visible

        async def name(self):
            return self._name

        async def is_visible(self):
            return self.visible

        async def children(self):
            return self._inside

        async def window_rectangle(self):
            return self.area

    button = Window("Button", 5, 6, 50, 30)
    page = Window("Page", 100, 60, 400, 300, Window("Other", 0, 0, 1, 1), button)
    windows = Windows(None)

    async def root():
        return Window("Root", 0, 0, 999, 599, page)

    windows._root = root
    box = lambda: asyncio.run(windows.box("Page", "Button"))
    assert box() == pytest.approx((0.105, 0.11, 0.05, 0.05))
    page.visible = False
    assert box() is None
    assert asyncio.run(windows.exists("Page", "Button")) and not asyncio.run(windows.exists("Page", "Gone"))


def test_the_design_pages_art_comes_from_the_game_and_is_made_once(tmp_path):
    from PIL import Image
    from tracker import book, launch

    data = launch.GAME / "Data" / "GameData"
    if not (data / "Root.wad").exists():
        pytest.skip("the game is not installed")
    fonts = book.prepare(data, tmp_path)
    assert [name for name, _, _ in fonts] == ["fancy", "normal"]
    for name, height, widths in fonts:
        assert len(widths.split()) == len(book.LETTERS)
        before, ink, after = map(int, widths.split()[ord("W") - 32].split(","))
        assert Image.open(tmp_path / name / f"{ord('W')}.png").size == (ink, int(height))
    for name in ("text.ttf", "leather.png", "red_rest_M.png", "gold_side.png"):
        assert (tmp_path / name).stat().st_size
    for name in [f"{kind}_{school}" for kind in ("cloth", "emblem", "spent") for school in book.SCHOOLS] + [f"job_{job}" for job in book.JOBS]:
        assert (tmp_path / f"{name}.png").exists(), name
    for state in book.STATES:
        button = Image.open(tmp_path / f"button_{state}.png")
        assert button.getpixel((0, 0))[3] == 0 and button.getpixel((32, 32))[3] == 255  # round
    (tmp_path / "left.png").unlink()
    assert book.prepare(data, tmp_path) == fonts and not (tmp_path / "left.png").exists()
