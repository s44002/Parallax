import logging
import os
import re
import shlex
import subprocess
import time
from pathlib import Path
from typing import Callable

import psutil

from . import injector
from .library import MODE_PERMANENT, MODE_SESSION, Game
from .scanner.heuristics import EXCLUDED_EXE

log = logging.getLogger(__name__)
POLL_SECONDS = 2
# Crash reporters, updaters and launchers living next to the game exe must not keep a session alive.
_IGNORED_SIBLINGS = re.compile(EXCLUDED_EXE.pattern + r"|launcher", re.IGNORECASE)


def _game_processes(game: Game) -> list[psutil.Process]:
    """Any process running from the game's folder counts (covers ACValhalla vs ACValhalla_Plus etc.)."""
    game_dir = str(game.game_dir).lower()
    target_name = game.process_name.lower()
    matches = []
    for proc in psutil.process_iter(["name", "exe"]):
        try:
            exe = (proc.info.get("exe") or "").lower()
            name = (proc.info.get("name") or "").lower()
        except (psutil.NoSuchProcess, psutil.AccessDenied):
            continue
        if name == target_name:
            matches.append(proc)
        elif exe and os.path.dirname(exe) == game_dir and not _IGNORED_SIBLINGS.search(name):
            matches.append(proc)
    return matches


def is_running(game: Game) -> bool:
    return bool(_game_processes(game))


def launch(game: Game) -> None:
    target = game.launch_target
    if "://" in target:
        log.info("Opening launcher URI %s", target)
        os.startfile(target)
        return
    exe = Path(target)
    args = shlex.split(game.launch_args, posix=False) if game.launch_args else []
    log.info("Starting %s %s", exe, args)
    subprocess.Popen([str(exe), *args], cwd=str(exe.parent), close_fds=True)


def wait_for_session(game: Game, status: Callable[[str], None]) -> bool:
    """Wait for the game to start, then until it (and any launcher-driven restart) has fully exited."""
    status(f"Waiting for {game.process_name} to start...")
    deadline = time.monotonic() + game.start_timeout
    while not is_running(game):
        if time.monotonic() > deadline:
            log.warning("Game never started within %ss", game.start_timeout)
            return False
        time.sleep(POLL_SECONDS)

    while True:
        status(f"{game.name} is running in 3D")
        while is_running(game):
            time.sleep(POLL_SECONDS)
        status("Game closed; checking for a restart...")
        grace_end = time.monotonic() + game.restart_grace
        restarted = False
        while time.monotonic() < grace_end:
            if is_running(game):
                restarted = True
                break
            time.sleep(POLL_SECONDS)
        if not restarted:
            return True
        log.info("Game restarted (launcher relaunch); continuing session")


def play(game: Game, status: Callable[[str], None] = lambda _m: None) -> None:
    """Full 3D session. Permanent installs are left in place; session installs are always removed."""
    mode = injector.installed_mode(game)
    temporary = mode != MODE_PERMANENT
    if is_running(game):
        raise RuntimeError(f"{game.name} is already running. Close it first so the 3D files can load.")

    if temporary:
        status("Copying 3D files...")
        injector.install(game, MODE_SESSION)
    try:
        launch(game)
        started = wait_for_session(game, status)
        if not started:
            raise RuntimeError(f"{game.name} did not start within {game.start_timeout} seconds.")
    finally:
        if temporary:
            status("Saving settings and removing 3D files...")
            injector.remove(game, sync=True)
        else:
            injector.sync_back(game)
    status("Done")
