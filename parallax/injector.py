import json
import logging
import os
import shutil
import time
import uuid
from pathlib import Path

from . import lenovo, paths, reshade
from .library import Game, patch_reshade_ini, sanitize_preset

log = logging.getLogger(__name__)

SYNC_BACK_FILES = ("ReShade.ini", "ReShadePreset.ini")


class InjectError(RuntimeError):
    pass


def is_writable(directory: Path) -> bool:
    probe = directory / f".parallax-write-test-{uuid.uuid4().hex}"
    try:
        probe.write_bytes(b"")
        probe.unlink()
        return True
    except OSError:
        return False


def manifest_path(game_dir: Path) -> Path:
    return game_dir / paths.MANIFEST_NAME


def read_manifest(game_dir: Path) -> dict | None:
    path = manifest_path(game_dir)
    if not path.exists():
        return None
    try:
        return json.loads(path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError):
        log.warning("Unreadable manifest at %s", path)
        return None


def installed_mode(game: Game) -> str | None:
    manifest = read_manifest(game.game_dir)
    return manifest.get("mode") if manifest else None


def _copy(src: Path, dest: Path) -> None:
    if dest.exists():
        os.chmod(dest, 0o666)
    shutil.copyfile(src, dest)


def _reshade_dll(pl: lenovo.Payload) -> Path:
    """Official ReShade has the in-game menu Lenovo stripped out; theirs is only a last resort."""
    dll = reshade.cached_dll()
    if dll is None:
        try:
            dll = reshade.ensure_latest()
        except Exception as exc:
            log.warning("Official ReShade unavailable (%s); using Lenovo's build without the in-game menu", exc)
            return pl.reshade_dll
    log.info("Using official ReShade %s", dll.parent.name)
    return dll


def install(game: Game, mode: str, owner_pid: int | None = None) -> None:
    game_dir = game.game_dir
    if not Path(game.game_exe).exists():
        raise InjectError(f"Game executable not found:\n{game.game_exe}")
    if not is_writable(game_dir):
        raise PermissionError(f"No write access to {game_dir}")

    existing = read_manifest(game_dir)
    if existing:
        if existing.get("game_id") == game.id:
            log.info("Files already installed for %s (mode=%s); refreshing", game.id, existing.get("mode"))
        else:
            raise InjectError(f"Another Parallax profile ({existing.get('game_id')}) is installed in this folder.")

    pl = lenovo.payload()
    sources: dict[str, Path] = {p.name: p for p in pl.files}
    for name in lenovo.PROFILE_FILES:
        src = game.profile_dir / name
        if not src.exists():
            raise InjectError(f"Profile file missing: {src}")
        sources[name] = src
    patch_reshade_ini(sources["ReShade.ini"])
    repaired = sanitize_preset(sources["ReShadePreset.ini"])
    if repaired:
        log.info("Repaired 3D pipeline settings in %s profile: %s", game.id, ", ".join(repaired))
    sources[game.proxy_dll] = _reshade_dll(pl)
    # The panel links against the official build's Dear ImGui; Lenovo's stripped ReShade can't host it.
    if sources[game.proxy_dll] != pl.reshade_dll and paths.PANEL_ADDON.exists():
        sources[paths.PANEL_ADDON.name] = paths.PANEL_ADDON

    backup_dir = game_dir / paths.BACKUP_DIR_NAME
    backups = dict(existing.get("backups", {})) if existing else {}
    already_ours = set(existing.get("files", [])) if existing else set()

    for name in sources:
        dest = game_dir / name
        if dest.exists() and name not in already_ours and name not in backups:
            backup_dir.mkdir(exist_ok=True)
            shutil.move(str(dest), str(backup_dir / name))
            backups[name] = name
            log.info("Backed up existing %s", dest)

    manifest = {
        "game_id": game.id,
        "mode": mode,
        "files": sorted(sources),
        "backups": backups,
        "owner_pid": owner_pid,
        "installed_at": time.strftime("%Y-%m-%d %H:%M:%S"),
    }
    manifest_path(game_dir).write_text(json.dumps(manifest, indent=2), encoding="utf-8")

    for name, src in sources.items():
        _copy(src, game_dir / name)
        log.info("Copied %s -> %s", src, game_dir / name)


def sync_back(game: Game) -> None:
    """Persist in-game ReShade tweaks (depth, pop-out, depth buffer choice) into the profile."""
    for name in SYNC_BACK_FILES:
        src = game.game_dir / name
        if src.exists():
            try:
                shutil.copyfile(src, game.profile_dir / name)
                log.info("Synced %s back to profile", name)
                if name == "ReShadePreset.ini":
                    repaired = sanitize_preset(game.profile_dir / name)
                    if repaired:
                        log.info("Kept the 3D pipeline intact while saving (%s)", ", ".join(repaired))
            except OSError as exc:
                log.warning("Could not sync %s: %s", name, exc)


def _collect_reshade_log(game: Game) -> None:
    """ReShade writes ReShade.log beside the game; keep it with Parallax's logs instead of leaving it behind."""
    # Helpers like crash reporters also load ReShade and get ReShade.log1, ReShade.log2, ...
    for src in game.game_dir.glob("ReShade.log*"):
        name = src.name
        if src.is_file():
            try:
                paths.LOG_DIR.mkdir(parents=True, exist_ok=True)
                shutil.move(str(src), str(paths.LOG_DIR / f"{game.id}-{name}"))
            except OSError as exc:
                log.warning("Could not collect %s: %s", src, exc)


def remove(game: Game, sync: bool = True) -> None:
    game_dir = game.game_dir
    manifest = read_manifest(game_dir)
    if not manifest:
        return
    if manifest.get("game_id") != game.id:
        raise InjectError(f"Files in this folder belong to profile {manifest.get('game_id')}.")
    if not is_writable(game_dir):
        raise PermissionError(f"No write access to {game_dir}")
    if sync:
        sync_back(game)
    _collect_reshade_log(game)

    locked = []
    for name in manifest.get("files", []):
        target = game_dir / name
        if target.exists():
            try:
                os.chmod(target, 0o666)
                target.unlink()
            except OSError as exc:
                locked.append(name)
                log.error("Could not delete %s: %s", target, exc)

    backup_dir = game_dir / paths.BACKUP_DIR_NAME
    for name in manifest.get("backups", {}):
        src = backup_dir / name
        if src.exists() and name not in locked:
            shutil.move(str(src), str(game_dir / name))
            log.info("Restored %s", name)
    if backup_dir.exists() and not any(backup_dir.iterdir()):
        backup_dir.rmdir()

    if locked:
        # Keep the manifest pointing at what is still there so the next cleanup can finish the job.
        manifest["files"] = locked
        manifest["backups"] = {k: v for k, v in manifest.get("backups", {}).items() if k in locked}
        manifest["owner_pid"] = None
        manifest_path(game_dir).write_text(json.dumps(manifest, indent=2), encoding="utf-8")
        raise InjectError(f"Some 3D files are still in use and will be removed later: {', '.join(locked)}")

    manifest_path(game_dir).unlink(missing_ok=True)
    log.info("Removed Parallax files from %s", game_dir)
