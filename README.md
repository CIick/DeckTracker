# Wizard101 deck tracker

A deck tracker in the style of Hearthstone Deck Tracker, drawn inside the Wizard101 window. During a duel it shows:

- **Right:** your deck, one row per spell, with pip cost, name, card art, the chance that the next card drawn is that spell, and copies left. A row dims when no copies are left. Above it are the round number and your win-loss record with this deck; below it, cards in hand and cards left in the deck.
- **Left:** the spells each opponent has cast so far, and how many times.
- **Hover over a row** to see the whole card (only if you have pictures of them, see [Good to know](#good-to-know)). If the row stands for more than one version of a spell, such as a trained one and one from your wand, you see each of them.

The classic design, which you start with:

![A duel with the classic design: the deck listed on the right, the opponent's spells on the left](docs/classic.jpg)

"Job lanes", one of the other designs, groups the same deck by what the spells do:

![The same duel with the Job lanes design](docs/job-lanes.jpg)

It keeps clear of the game's own planning screen: your hand, the Pass, Draw and Flee buttons, the name plates and the globes. In a small or square window the wide designs become one column while you pick a card. When you point at your hand and it spreads out, the panels slide towards the edge until you move away. Lists that open when you point at the tracker, or hold Alt, can still cover your hand while they are open.

It appears when a duel starts and hides when it ends. Clicks go through to the game, except on the button and page for choosing a design.

## Choose a design

There are 40 ways to show your deck, most of them made for decks with many different spells, where the classic list gets too small to read. They are drawn with the game's own art and font, read from your installed game.

1. Press **Escape** in the game. On the settings page, click the **cards button** above Idle and Help. It opens a page in the book.
2. The red arrows turn through the seven groups. Point at a design to see it on the right-hand page with your equipped deck, or the current one if you are in a duel.
3. Click it to use it, then **OK**. The game's own tabs along the top work as always and close the page too.

![The page for choosing a design, in the game's settings book](docs/design-page.jpg)

The choice is for every game window on this PC and is kept in `design.txt` in the [data folder](#your-files). Delete that file to go back to the classic design. The deck is hidden while the settings page is open, so that it does not cover the buttons.

For a wide deck, try **G4** (every name left, under headings with your odds, in a slim panel), **A4** (every spell, two columns) or **G3** (odds only, with the full list when you point at it).

## Install

1. Download `DeckTrackerSetup.exe` from [Releases](https://github.com/CIick/DeckTracker/releases) and run it. It finds your Wizard101, from KingsIsle or Steam, and asks you to confirm the folder.
2. Start the game however you normally do. If it was open, close it and start it again.

There is nothing else to install or keep open, and it does not need administrator rights. To update, close the game and run the newer installer.

**To uninstall,** close the game and remove "Deck Tracker for Wizard101" in Windows Settings, under Apps.

**By hand:** the installer only adds one file, which you can also download by itself. Put `msimg32.dll` in the game's `Bin` folder, next to `WizardGraphicalClient.exe`, and delete it to uninstall. The folder is usually `C:\ProgramData\KingsIsle Entertainment\Wizard101\Bin`.

**Read [Account risk](#good-to-know) first.** Windows may warn that the installer is from an unknown publisher, because it is not signed. Antivirus programs may also flag the DLL: it is unsigned too, and takes the place of a Windows library to load into a game, which is also how some malware works. Windows Defender has blocked an earlier version. Please don't take our word that it is safe; see [Check it yourself](#check-it-yourself).

## Your files

The tracker keeps these in `%LOCALAPPDATA%\DeckTracker` (paste that into the address bar of a folder window). Deleting the folder starts you over.

- `record.txt`: your wins and losses, one line per duel
- `design.txt`: the design you chose
- `log.txt`: what the tracker has been doing, for when something goes wrong

## Check it yourself

- **What it does to the game:** it draws on top of each frame, watches mouse clicks for its own buttons, and reads the game's memory and data files. It never writes to the game's memory or changes its code or files. It does not play cards, move your character, or read or ask for your password. The two things it hooks into belong to Windows: Direct3D, in `src/overlay/renderer.cpp`, and the window's messages, in `src/overlay/input.cpp`.
- **What it sends:** nothing. There is no network code in it, and it starts no other programs.
- **Where the downloads come from:** GitHub builds each release from the tagged commit with [this workflow](.github/workflows/build.yml); nobody uploads it by hand. With the [GitHub CLI](https://cli.github.com/) you can check that your copy is one of those builds:

  ```powershell
  gh attestation verify DeckTrackerSetup.exe --repo CIick/DeckTracker
  ```

- **Other people's code:** the DLL includes [Dear ImGui](https://github.com/ocornut/imgui), [Luau](https://github.com/luau-lang/luau), [MinHook](https://github.com/YimMenu/minhook) and [stb_image](https://github.com/nothings/stb), at the exact versions in `CMakeLists.txt`.

## Build it yourself

You need Git, PowerShell 7, and Visual Studio 2022 or 2026 with the C++ tools. In the project folder:

```powershell
pwsh -File build.ps1
```

That makes `build\Release\msimg32.dll`. To run the tests, which do not need the game:

```powershell
build\Release\tracker_tests.exe
python -m pip install pytest
python -m pytest
```

The first tests the counting, the record, the message to the overlay and the reading of memory. The second runs the overlay script in every design with several kinds of deck.

`pwsh -File package.ps1` then makes the installer, `dist\DeckTrackerSetup.exe`, from `installer.iss`. It downloads a fixed version of [Inno Setup](https://jrsoftware.org/isinfo.php) into `build` for that. `pwsh -File tests/test_installer.ps1` tries the installer on a pretend game folder.

To change a design or add one, copy `src/overlay/deck_tracker.luau` into the [data folder](#your-files) and edit it there. The game uses that copy instead of the one in the DLL, and a saved change shows up within a second or so.

To make a release, push a tag such as `v1.0.0`.

## Good to know

- **Every window is tracked.** Each Wizard101 window you open gets its own overlay. Characters with the same deck list share a record.
- **Counts start from your equipped deck** plus the cards your gear adds, minus every card seen in your hand. If you log back in to the middle of a duel, cards you already played are not known, so the count is too high for that duel. Spells opponents cast before then are missing too.
- **Whole cards on hover** are pictures you supply: `cards\<spell number>.png` in the data folder. The program that drew ours is not public. Without them everything else works.
- **Hovered cards show the spell's own numbers**, without your gear's boosts or an enchantment.
- **Treasure cards** drawn from the side deck count as cards in hand, but not as draws from the main deck.
- **The record is per deck list.** Changing the cards in your deck starts a new record. Fleeing or dying counts as a loss. A duel cut short by a disconnect or by logging out is not recorded.
- **After a game patch** the tracker may need an update. `log.txt` shows what it could not find.
- **Account risk:** this loads a DLL into the game and reads its memory. KingsIsle may ban accounts for that, and it applies to every account you play while it is installed.

## How it fits together

| Part | Job |
| --- | --- |
| `src/main.cpp` | Stands in for `msimg32.dll`, a small Windows library the game loads at startup, passes its functions on to Windows, and starts the rest |
| `src/overlay/` | Hooks Direct3D 9 and runs the overlay script, `deck_tracker.luau`, which draws everything you see |
| `src/tracker/memory.cpp` | The only code that reads the game's memory |
| `src/tracker/reader.cpp` | Finds the duel, my deck and a few of the game's windows in it |
| `src/tracker/model.cpp` | Deck counts, draw chances, opponents' casts, who won |
| `src/tracker/catalog.cpp`, `archive.cpp` | Spell names, costs and art from the game's own files |
| `src/tracker/book.cpp`, `picture.cpp` | Makes the panels and the design page out of the game's own art and fonts, in memory |
| `src/tracker/record.cpp` | Win-loss record |
| `src/tracker/tracker.cpp`, `view.cpp` | Ties it together, and turns the duel into the text message the script draws |

## Credits and licence

The idea of a small DLL with a Luau script inside comes from [Midas](https://github.com/MidasModLoader/Midas). The code here was written separately, and has none of Midas's hardware ID spoofer or game hooks. Where things are in the game's memory comes from [wizwalker](https://github.com/Deimos-Wizard101/Wizwalker), and how its data files are laid out from [katsuba](https://github.com/vbe0201/katsuba).

This project is under the [GNU GPL, version 3 or later](LICENSE), like wizwalker. Not affiliated with KingsIsle Entertainment.
