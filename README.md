# Wizard101 deck tracker

A deck tracker in the style of Hearthstone Deck Tracker, drawn inside the Wizard101 window. During a duel it shows:

- **Right:** your deck, one row per spell, with pip cost, name, card art, the chance that the next card drawn is that spell, and copies left. A row dims when no copies are left. Above it are the round number and your win-loss record with this deck; below it, cards in hand and cards left in the deck.
- **Left:** the spells each opponent has cast so far, and how many times.
- **Hover over a row** to see the whole card (needs an extra program, see [Good to know](#good-to-know)). If the row stands for more than one version of a spell, such as a trained one and one from your wand, you see each of them.

It keeps clear of the game's own planning screen: your hand, the Pass, Draw and Flee buttons, the name plates and the globes. In a small or square window the wide designs become one column while you pick a card. When you point at your hand and it spreads out, the panels slide towards the edge until you move away. Lists that open when you point at the tracker, or hold Alt, can still cover your hand while they are open.

It appears when a duel starts and hides when it ends. Clicks go through to the game, except on the button and page for choosing a design.

## Choose a design

There are 40 ways to show your deck, most of them made for decks with many different spells, where the classic list gets too small to read. They are drawn with the game's own art and font, read from your installed game.

1. Press **Escape** in the game. On the settings page, click the **cards button** above Idle and Help. It opens a page in the book.
2. The red arrows turn through the seven groups. Point at a design to see it on the right-hand page with your equipped deck, or the current one if you are in a duel.
3. Click it to use it, then **OK**. The game's own tabs along the top work as always and close the page too.

The choice is for every game window on this PC and is kept in `data/design.txt`. Delete that file to go back to the classic design. The deck is hidden while the settings page is open, so that it does not cover the buttons.

For a wide deck, try **G4** (every name left, under headings with your odds, in a slim panel), **A4** (every spell, two columns) or **G3** (odds only, with the full list when you point at it).

## Install

You need Windows, Wizard101 in its usual folder (`C:\ProgramData\KingsIsle Entertainment\Wizard101`) and [uv](https://docs.astral.sh/uv/getting-started/installation/), which fetches Python for you.

1. Download `DeckTracker.zip` from [Releases](https://github.com/CIick/DeckTracker/releases) and unpack it somewhere it can stay.
2. Double-click **Setup**. It downloads Python and the packages in `requirements.txt` into this folder.
3. Double-click **Turn on**.

**Read [Account risk](#good-to-know) first.** Antivirus programs may also flag the DLL: it is unsigned and takes the place of a Windows library to load into a game, which is also how some malware works. Windows Defender has blocked it before. Please don't take our word that it is safe; see [Check it yourself](#check-it-yourself).

## Use

Double-click **Turn on**, then open Wizard101 however you normally do. The tracker starts and closes with the game; there is no window to keep open.

- After an update, run **Turn on** again. Games that are already open keep the old version until you reopen them.
- **Turn off** stops it for every game window you open afterwards. If a game is open, close it and run **Turn off** again to remove the last file.
- Your record is in `data/history.db`. Delete it while the game is closed to start over.
- To change a design or add one, edit `midas/mods/deck_tracker.luau`. A saved change shows up in the running game within a second or so.

## Uninstall

Close Wizard101 and double-click **Turn off**. That removes the two files it added to the game's `Bin` folder, `msimg32.dll` and `deck_tracker.txt`. Then delete this folder.

## Check it yourself

- **What it does to the game:** the DLL draws on top of each frame, watches mouse clicks for its own buttons, and starts the Python tracker. The tracker only reads the game's memory. Neither plays cards, moves your character, or reads or asks for your password. `midas/src` is all of our DLL code, about 800 lines.
- **What it sends:** nothing leaves your PC. The DLL and the tracker talk over a named pipe on your own machine. Only **Setup** and the build download anything.
- **Where the DLL comes from:** GitHub builds each release from the tagged commit with [this workflow](.github/workflows/build.yml); nobody uploads it by hand. With the [GitHub CLI](https://cli.github.com/) you can check that a download is one of those builds:

  ```powershell
  gh attestation verify DeckTracker.zip --repo CIick/DeckTracker
  gh attestation verify msimg32.dll --repo CIick/DeckTracker
  ```

- **Other people's code:** the DLL includes [Dear ImGui](https://github.com/ocornut/imgui), [Luau](https://github.com/luau-lang/luau) and [MinHook](https://github.com/YimMenu/minhook), at the versions in `midas/scripts/deps.cmake`. The tracker uses the packages in `requirements.txt`, each fixed to one version and checksum.

## Build it yourself

You need Git, uv, PowerShell 7, and Visual Studio 2022 or 2026 with the C++ tools. In the project folder:

```powershell
uv venv --python 3.13 .venv
uv pip install --python .venv -r requirements-dev.txt
pwsh -File build.ps1
.venv\Scripts\python -m pytest
```

Then double-click **Turn on**. If you move this folder, run **Turn on** again.

`tests/test_overlay.py` runs the overlay script outside the game, in every design with several kinds of deck; `build.ps1` builds the small program it needs. One test needs the game installed and is skipped without it.

To make a release, push a tag such as `v0.2.0`.

## Good to know

- **Every client is tracked.** While it is on, each Wizard101 window you open gets its own overlay. Windows that were already open are not touched. Characters with the same deck list share a record.
- **Counts start from your equipped deck** plus the cards your gear adds, minus every card seen in your hand. If you log back in to the middle of a duel, cards you already played are not known, so the count is too high for that duel. Spells opponents cast before then are missing too.
- **Whole cards on hover** are drawn by a separate program, `wiz-render`, which is not public. Without it everything else works. If you have its source, build with `build.ps1 -CardRenderer <path to its server folder>`.
- **Hovered cards show the spell's own numbers**, without your gear's boosts or an enchantment.
- **Treasure cards** drawn from the side deck count as cards in hand, but not as draws from the main deck.
- **The record is per deck list.** Changing the cards in your deck starts a new record. Fleeing or dying counts as a loss. A duel cut short by a disconnect or by logging out is not recorded.
- **After a game patch** the tracker may need a newer wizwalker or a new `data/types.json`. `run/midas.log` shows what the DLL is doing and `run/tracker.log` what the tracker is doing.
- **Account risk:** this loads a DLL into the game and reads its memory. KingsIsle may ban accounts for that, and it applies to every account you play while it is on.

## How it fits together

| Part | Job |
| --- | --- |
| `midas/` | The DLL: stands in for `msimg32.dll`, a small Windows library the game loads at startup, passes its functions on to Windows, starts the tracker, hooks Direct3D 9 and runs the Luau overlay script |
| `tracker/reader.py` | Reads the duel through wizwalker, with memory reads only and no hooks |
| `tracker/windows.py` | Finds the game's settings page and deck counter on screen, also without hooks |
| `tracker/book.py` | Saves the game's own art and fonts to `run/book`, for the deck panels and the design page |
| `tracker/model.py` | Deck counts, draw chances, opponents' casts, who won |
| `tracker/cards.py` | Has `wiz-render`, if you have it, draw each card once, from the installed game's files, and keeps the pictures in `run/cards` |
| `tracker/store.py` | Win-loss record (SQLite) |
| `tracker/catalog.py` | Spell names, costs and art from the game's own files |
| `data/types.json` | The layout of the game's data classes, needed to read its files |

The tracker sends the DLL a small text message over a named pipe whenever something changes. If the tracker stops, the overlay hides.

## Credits and licence

The idea of a small DLL with a Luau script inside comes from [Midas](https://github.com/MidasModLoader/Midas). The code here was written separately, and has none of Midas's hardware ID spoofer or game hooks. Reading the game's memory is done by [wizwalker](https://github.com/Deimos-Wizard101/Wizwalker).

This project is under the [GNU GPL, version 3 or later](LICENSE), the same as wizwalker. Not affiliated with KingsIsle Entertainment.
