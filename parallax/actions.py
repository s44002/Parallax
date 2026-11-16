import logging
from pathlib import Path
from typing import Callable

from . import injector, runner, system
from .library import MODE_PERMANENT, MODE_SESSION, Game

log = logging.getLogger(__name__)


class NeedsElevation(Exception):
    pass


def _needs_elevation(game: Game) -> bool:
    return not system.is_admin() and not injector.is_writable(game.game_dir)


def play(game: Game, status: Callable[[str], None] = lambda _m: None) -> bool:
    """Run a full session. Returns False when it was handed off to an elevated copy of Parallax."""
    if _needs_elevation(game):
        log.info("Elevating to play %s", game.id)
        system.run_elevated(["play", game.id], wait=False)
        return False
    runner.play(game, status)
    return True


def install_permanent(game: Game) -> None:
    if _needs_elevation(game):
        if system.run_elevated(["install", game.id]) != 0:
            raise RuntimeError("Elevated install failed or was cancelled. See the log for details.")
        return
    injector.install(game, MODE_PERMANENT)


def remove_files(game: Game) -> None:
    if _needs_elevation(game):
        if system.run_elevated(["remove", game.id]) != 0:
            raise RuntimeError("Elevated removal failed or was cancelled. See the log for details.")
        return
    injector.remove(game, sync=True)


def repair_stale_sessions(games: list[Game]) -> list[str]:
    """Finish cleaning sessions that were interrupted (crash, reboot, locked file) once the game is closed."""
    snapshot = runner.process_snapshot()
    repaired = []
    for game in games:
        if injector.installed_mode(game) != MODE_SESSION:
            continue
        if runner.session_owner_alive(game) or runner.is_running(game, snapshot):
            continue
        try:
            injector.remove(game, sync=True)
            repaired.append(game.id)
            log.info("Cleaned up interrupted session for %s", game.id)
        except Exception as exc:
            log.warning("Could not clean up %s yet: %s", game.id, exc)
    return repaired


def shortcut_path(game: Game) -> Path:
    return system.desktop_dir() / f"{system.safe_filename(game.name)} (3D).lnk"


LAUNCHER_EXE = Path(__file__).resolve().parents[1] / "Parallax.exe"


def create_desktop_shortcut(game: Game) -> Path:
    """Shortcuts go through Parallax.exe when present so they get the same elevation as the app."""
    lnk = shortcut_path(game)
    use_launcher = LAUNCHER_EXE.exists()
    system.create_shortcut(
        lnk,
        target=str(LAUNCHER_EXE) if use_launcher else system.python_gui_exe(),
        arguments=f"play {game.id}" if use_launcher else f"-m parallax play {game.id}",
        working_dir=str(game.game_dir),
        icon=f"{game.game_exe},0",
        description=f"Play {game.name} in glasses-free 3D with Parallax",
    )
    log.info("Created shortcut %s", lnk)
    return lnk
