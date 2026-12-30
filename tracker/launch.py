"""Find one Wizard101 client.

Other clients may be running on this machine. Everything here is keyed on a
process id; windows are never picked by title, order, or "whichever is new".
"""

from __future__ import annotations

import asyncio
import ctypes
import time
from ctypes import wintypes
from pathlib import Path

from wizwalker import Client, utils

PROJECT = Path(__file__).resolve().parent.parent
GAME = Path(r"C:\ProgramData\KingsIsle Entertainment\Wizard101")
BIN = GAME / "Bin"
RUN_DIR = PROJECT / "run"


def _creation_time(pid: int) -> int | None:
    """Process creation time, used to notice a recycled process id."""
    k32 = ctypes.WinDLL("kernel32", use_last_error=True)
    k32.OpenProcess.restype = wintypes.HANDLE
    handle = k32.OpenProcess(0x1000, False, pid)
    if not handle:
        return None
    try:
        times = [wintypes.FILETIME() for _ in range(4)]
        code = wintypes.DWORD()
        k32.GetExitCodeProcess(wintypes.HANDLE(handle), ctypes.byref(code))
        if code.value != 259:  # STILL_ACTIVE
            return None
        if not k32.GetProcessTimes(wintypes.HANDLE(handle), *map(ctypes.byref, times)):
            return None
        return (times[0].dwHighDateTime << 32) | times[0].dwLowDateTime
    finally:
        k32.CloseHandle(wintypes.HANDLE(handle))


def window_of(pid: int) -> int | None:
    for handle in utils.get_all_wizard_handles():
        if utils.get_pid_from_handle(handle) == pid:
            return handle
    return None


async def attach(pid: int, timeout: float = 90) -> Client:
    end = time.monotonic() + timeout
    while time.monotonic() < end:
        if handle := window_of(pid):
            client = Client(handle)
            if client.process_id != pid:
                raise RuntimeError("window does not belong to that client")
            return client
        if _creation_time(pid) is None:
            raise ProcessLookupError("the client closed before opening its window")
        await asyncio.sleep(0.5)
    raise TimeoutError("the client never opened its window")
