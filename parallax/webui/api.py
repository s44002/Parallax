import json
import logging
import os
import subprocess
import threading
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import psutil

from .. import __version__, actions, art, injector, lenovo, pe, reshade, runner, system
from ..library import MODE_PERMANENT, PROXY_CHOICES, Game, Library, create_profile, read_depth_popout, write_depth_popout
from ..scanner import scan_all
from ..scanner.heuristics import resolve_in_dir

log = logging.getLogger(__name__)


def _boe_service_running() -> bool:
    try:
        return psutil.win_service_get("BOE3DService").status() == "running"
    except Exception:
        return False


class Api:
    """Every public method is callable from JS as window.pywebview.api.<name>(...)."""

    def __init__(self):
        self._library = Library()
        self._window = None
        self._scan_results = []

    def _attach(self, window) -> None:
        self._window = window

    def _emit(self, event: str, payload) -> None:
        if self._window:
            detail = json.dumps({"event": event, "payload": payload})
            self._window.evaluate_js(f"window.dispatchEvent(new CustomEvent('parallax', {{detail: {detail}}}))")

    # ---------- serialization ----------
    def _game_dict(self, g: Game, snapshot=None, art_index: dict | None = None) -> dict:
        depth, popout = read_depth_popout(g)
        index = art_index if art_index is not None else art._load_index()
        files = index.get(g.id, {}).get("files", {})
        return {
            "id": g.id, "name": g.name, "gameExe": g.game_exe, "launch": g.launch, "launchArgs": g.launch_args,
            "source": g.source, "template": g.template, "templateLabel": lenovo.preset_label(g.template),
            "proxyDll": g.proxy_dll, "graphicsApi": g.graphics_api, "anticheat": g.anticheat,
            "supported": g.graphics_api in pe.SUPPORTED_APIS or g.graphics_api == pe.API_UNKNOWN,
            "startTimeout": g.start_timeout, "restartGrace": g.restart_grace,
            "depth": depth, "popout": popout, "exists": Path(g.game_exe).exists(),
            "art": {k: art.url_for(v) for k, v in files.items()},
            **self._status(g, snapshot),
        }

    def _status(self, g: Game, snapshot=None) -> dict:
        return {"mode": injector.installed_mode(g), "running": runner.is_running(g, snapshot)}

    # ---------- app ----------
    def log_timing(self, stage: str) -> None:
        log.info("startup: %s at %.2fs", stage, time.time() - psutil.Process().create_time())

    def bootstrap(self) -> dict:
        self.log_timing("bootstrap requested")
        threading.Thread(target=self._fetch_all_art, daemon=True).start()
        threading.Thread(target=self._repair_sessions, daemon=True).start()
        reshade.ensure_in_background()
        return {
            "version": __version__,
            "lenovoInstalled": lenovo.is_installed(),
            "boeService": _boe_service_running(),
            "reshadeVersion": next(iter(reshade.installed_versions()), None),
            "hotkeys": [{"action": a, "keys": k.split("+")} for a, k in lenovo.read_hotkeys()],
            "presets": [{"id": p, "label": lenovo.preset_label(p)} for p in lenovo.list_presets()],
            "proxyChoices": list(PROXY_CHOICES),
            "settings": system.load_settings(),
            "games": self.get_games(),
        }

    def _repair_sessions(self) -> None:
        for game_id in actions.repair_stale_sessions(list(self._library.games.values())):
            self._emit("game-updated", self._game_dict(self._library.games[game_id]))

    def _fetch_all_art(self) -> None:
        index = art._load_index()
        missing = [g for g in self._library.games.values() if g.id not in index]
        with ThreadPoolExecutor(max_workers=6) as pool:
            for game in pool.map(lambda g: (art.ensure_art(g.id, g.name, g.launch), g)[1], missing):
                self._emit("game-updated", self._game_dict(game))

    def get_games(self) -> list[dict]:
        snapshot, index = runner.process_snapshot(), art._load_index()
        return [self._game_dict(g, snapshot, index) for g in sorted(self._library.games.values(), key=lambda g: g.name.lower())]

    def get_status(self) -> dict:
        snapshot = runner.process_snapshot()
        return {g.id: self._status(g, snapshot) for g in self._library.games.values()}

    # ---------- game actions ----------
    def _game(self, game_id: str) -> Game:
        game = self._library.games.get(game_id)
        if game is None:
            raise ValueError(f"Unknown game {game_id}")
        return game

    def play(self, game_id: str) -> dict:
        game = self._game(game_id)
        if runner.session_owner_alive(game):
            return {"ok": False, "error": f"{game.name} is already starting. Approve the admin prompt if one is waiting."}
        if runner.is_running(game):
            return {"ok": False, "error": f"{game.name} is already running. Close it first so the 3D files can load."}
        flags = subprocess.DETACHED_PROCESS | subprocess.CREATE_NEW_PROCESS_GROUP
        subprocess.Popen([system.python_gui_exe(), "-m", "parallax", "play", game.id], creationflags=flags, close_fds=True)
        return {"ok": True}

    def set_permanent(self, game_id: str, enabled: bool) -> dict:
        game = self._game(game_id)
        try:
            if enabled:
                actions.install_permanent(game)
            else:
                if runner.is_running(game):
                    return {"ok": False, "error": "Close the game before removing its 3D files."}
                actions.remove_files(game)
        except Exception as exc:
            log.exception("set_permanent failed")
            return {"ok": False, "error": str(exc)}
        return {"ok": True, "game": self._game_dict(game)}

    def create_shortcut(self, game_id: str) -> dict:
        try:
            lnk = actions.create_desktop_shortcut(self._game(game_id))
            return {"ok": True, "path": str(lnk)}
        except Exception as exc:
            return {"ok": False, "error": str(exc)}

    def set_tuning(self, game_id: str, depth: float, popout: float) -> dict:
        game = self._game(game_id)
        write_depth_popout(game, float(depth), float(popout))
        if injector.installed_mode(game) == MODE_PERMANENT and not runner.is_running(game):
            try:
                injector.install(game, MODE_PERMANENT)
            except Exception as exc:
                return {"ok": False, "error": f"Saved to profile, but could not update the game folder: {exc}"}
        return {"ok": True}

    def reset_profile(self, game_id: str, preset: str) -> dict:
        game = self._game(game_id)
        if injector.installed_mode(game):
            return {"ok": False, "error": "Remove the installed 3D files before resetting the profile."}
        game.template = preset
        create_profile(game, overwrite=True)
        self._library.update(game)
        return {"ok": True, "game": self._game_dict(game)}

    def update_game(self, game_id: str, fields: dict) -> dict:
        game = self._game(game_id)
        if injector.installed_mode(game) and fields.get("gameExe", game.game_exe) != game.game_exe:
            return {"ok": False, "error": "Remove the installed 3D files before changing the game executable."}
        mapping = {"name": "name", "gameExe": "game_exe", "launch": "launch", "launchArgs": "launch_args",
                   "proxyDll": "proxy_dll", "startTimeout": "start_timeout", "restartGrace": "restart_grace"}
        for key, attr in mapping.items():
            if key in fields:
                setattr(game, attr, fields[key])
        if "gameExe" in fields:
            info = pe.read_pe(game.game_exe)
            game.graphics_api = info.graphics_api if info else pe.API_UNKNOWN
            game.anticheat = pe.detect_anticheat(game.game_dir)
        self._library.update(game)
        return {"ok": True, "game": self._game_dict(game)}

    def remove_game(self, game_id: str) -> dict:
        game = self._game(game_id)
        try:
            if injector.installed_mode(game):
                actions.remove_files(game)
        except Exception as exc:
            return {"ok": False, "error": f"Could not remove the 3D files first: {exc}"}
        shortcut = actions.shortcut_path(game)
        if shortcut.exists():
            shortcut.unlink()
        art.forget(game.id)
        self._library.remove(game.id)
        return {"ok": True}

    def open_folder(self, game_id: str, which: str) -> None:
        game = self._game(game_id)
        target = game.profile_dir if which == "profile" else game.game_dir
        target.mkdir(parents=True, exist_ok=True)
        os.startfile(target)

    def open_logs(self) -> None:
        from .. import paths
        os.startfile(paths.LOG_DIR)

    # ---------- adding games ----------
    def inspect_exe(self, path: str) -> dict:
        exe = Path(path)
        if not exe.is_file():
            return {"ok": False, "error": "File not found"}
        choice = resolve_in_dir(exe.parent, exe)
        game_exe = choice.game_exe if choice else exe
        launch = str(exe) if choice and choice.game_exe != exe else ""
        info = pe.read_pe(game_exe)
        generic = {"win64", "bin", "x64", "binaries", "game"}
        name = exe.parent.name if exe.parent.name.lower() not in generic else exe.stem
        return {
            "ok": True, "name": name, "gameExe": str(game_exe), "launch": launch,
            "graphicsApi": choice.api if choice else (info.graphics_api if info else pe.API_UNKNOWN),
            "is64": bool(info and info.is_64bit), "anticheat": pe.detect_anticheat(game_exe.parent),
            "preset": lenovo.preset_for_exe(game_exe) or "Default",
        }

    def add_game(self, data: dict) -> dict:
        info = pe.read_pe(data["gameExe"])
        game = Game(
            id="", name=data["name"].strip(), game_exe=data["gameExe"], launch=data.get("launch", ""),
            launch_args=data.get("launchArgs", ""), source=data.get("source", "manual"),
            template=data.get("preset") or "Default", graphics_api=data.get("graphicsApi") or (info.graphics_api if info else pe.API_UNKNOWN),
            anticheat=data.get("anticheat") or [],
        )
        game = self._library.add(game)
        threading.Thread(target=self._art_then_emit, args=(game,), daemon=True).start()
        return {"ok": True, "game": self._game_dict(game)}

    def _art_then_emit(self, game: Game) -> None:
        art.ensure_art(game.id, game.name, game.launch)
        self._emit("game-updated", self._game_dict(game))

    def pick_exe(self) -> str | None:
        import webview
        result = self._window.create_file_dialog(webview.OPEN_DIALOG, file_types=("Programs (*.exe)",))
        return result[0] if result else None

    def pick_folder(self) -> str | None:
        import webview
        result = self._window.create_file_dialog(webview.FOLDER_DIALOG)
        return result[0] if result else None

    # ---------- scanning ----------
    def scan(self, custom_folders: list[str]) -> list[dict]:
        settings = system.load_settings()
        settings["custom_folders"] = custom_folders
        system.save_settings(settings)
        candidates = scan_all(custom_folders, lambda msg: self._emit("scan-progress", msg))
        self._scan_results = candidates
        result = []
        for i, c in enumerate(candidates):
            result.append({
                "index": i, "name": c.name, "source": c.source, "gameExe": str(c.game_exe), "launch": c.launch,
                "graphicsApi": c.graphics_api, "anticheat": c.anticheat, "preset": c.preset,
                "presetLabel": lenovo.preset_label(c.preset) if c.preset else None,
                "supported": c.graphics_api in pe.SUPPORTED_APIS,
                "inLibrary": self._library.find_by_exe(str(c.game_exe)) is not None,
            })
        return result

    def add_scanned(self, indexes: list[int]) -> list[dict]:
        added = []
        for i in indexes:
            c = self._scan_results[i]
            if self._library.find_by_exe(str(c.game_exe)):
                continue
            game = self._library.add(Game(
                id="", name=c.name, game_exe=str(c.game_exe), launch=c.launch, source=c.source,
                template=c.preset or "Default", graphics_api=c.graphics_api, anticheat=c.anticheat,
                restart_grace=45 if c.source == "Ubisoft" else 20,
            ))
            added.append(game)
        threading.Thread(target=self._fetch_all_art, daemon=True).start()
        return [self._game_dict(g) for g in added]

    def save_settings(self, settings: dict) -> None:
        current = system.load_settings()
        current.update(settings)
        system.save_settings(current)

    # ---------- window ----------
    def window_minimize(self) -> None:
        self._window.minimize()

    def window_toggle_maximize(self) -> None:
        if getattr(self, "_maximized", False):
            self._window.restore()
        else:
            self._window.maximize()
        self._maximized = not getattr(self, "_maximized", False)

    def window_close(self) -> None:
        self._window.destroy()
