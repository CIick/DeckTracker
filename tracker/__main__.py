"""python -m tracker install | uninstall

The DLL runs ``python -m tracker watch <pid>`` by itself for each game client.
"""

from __future__ import annotations

import argparse
import asyncio
import filecmp
import shutil
import sys
import time
import traceback

from . import launch
from .app import Tracker

BUILT = launch.PROJECT / "build" / "Release" / "msimg32.dll"
INSTALLED = launch.BIN / "msimg32.dll"
# Tells the DLL where this project is. Without it the DLL does nothing.
SWITCH = launch.BIN / "deck_tracker.txt"


def _clear_old_dlls() -> bool:
    """Delete DLLs set aside by earlier updates; False if a game still uses one."""
    clear = True
    for old in launch.BIN.glob("msimg32.old-*.dll"):
        try:
            old.unlink()
        except PermissionError:
            clear = False
    return clear


def install() -> None:
    _clear_old_dlls()
    if not BUILT.exists():
        sys.exit("The DLL is not built yet. Run build.ps1 first.")
    if not (INSTALLED.exists() and filecmp.cmp(BUILT, INSTALLED, shallow=False)):
        if INSTALLED.exists():
            # Open games keep using the old one, which Windows lets us move but not replace.
            INSTALLED.rename(launch.BIN / f"msimg32.old-{int(time.time())}.dll")
        shutil.copyfile(BUILT, INSTALLED)
        _clear_old_dlls()
    SWITCH.write_text(str(launch.PROJECT), encoding="utf-8")
    print("The deck tracker is ON. It starts with every Wizard101 window you open from now on.")


def uninstall() -> None:
    SWITCH.unlink(missing_ok=True)
    print("The deck tracker is OFF for every Wizard101 window you open from now on.")
    clear = _clear_old_dlls()
    try:
        INSTALLED.unlink(missing_ok=True)
    except PermissionError:
        clear = False
    if not clear:
        sys.exit("To remove its file too, close every Wizard101 window and run this again.")
    print("Its files are gone from the game folder.")


def log(text: str, pid: int) -> None:
    with open(launch.RUN_DIR / "tracker.log", "a", encoding="utf-8") as file:
        file.write(f"{time.strftime('%H:%M:%S')} [{pid}] {text}\n")


async def watch(pid: int) -> None:
    """Track one client until it closes. Has no window, so everything goes to the log."""
    try:
        client = await launch.attach(pid, timeout=300)
        log("tracking", pid)
        await Tracker(client, lambda text: log(text, pid)).run()
        log("game closed", pid)
    except ProcessLookupError:
        log("game closed before its window opened", pid)
    except Exception:
        log(traceback.format_exc(), pid)
        raise


def main() -> None:
    parser = argparse.ArgumentParser(prog="tracker", description="Wizard101 deck tracker")
    commands = parser.add_subparsers(dest="command", required=True)
    commands.add_parser("install", help="turn the tracker on for every client opened from now on")
    commands.add_parser("uninstall", help="turn it off and remove it from the game folder")
    commands.add_parser("watch", help="used by the DLL").add_argument("pid", type=int)
    args = parser.parse_args()
    if args.command == "watch":
        asyncio.run(watch(args.pid))
    else:
        {"install": install, "uninstall": uninstall}[args.command]()


if __name__ == "__main__":
    main()
