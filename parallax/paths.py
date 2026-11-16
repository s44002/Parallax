import os
from pathlib import Path

LENOVO_3D_ROOT = Path(r"C:\Program Files\Lenovo\Lenovo 3D Studio")
LENOVO_GAME_ENGINE = LENOVO_3D_ROOT / "Game Engine"
LENOVO_GAME_DLL = LENOVO_GAME_ENGINE / "GameDll"
LENOVO_WEAVE_DIR = LENOVO_GAME_DLL / "weave"
LENOVO_CONFIG_DIR = LENOVO_GAME_ENGINE / "Config"
LENOVO_HOTKEY_INI = LENOVO_GAME_ENGINE / "Hotkey" / "Hotkey.ini"

# Game Engine writes per-user overrides here; they win over the Program Files copies.
LENOVO_USER_DIR = Path(os.environ.get("PROGRAMDATA", r"C:\ProgramData")) / "Lenovo_3DDir" / "GameEngine" / (os.environ.get("USERNAME") or "Default")
LENOVO_USER_CONFIG_DIR = LENOVO_USER_DIR / "Config"
LENOVO_USER_HOTKEY_INI = LENOVO_USER_DIR / "Hotkey" / "Hotkey.ini"

DATA_DIR = Path(os.environ.get("LOCALAPPDATA", Path.home() / "AppData" / "Local")) / "Parallax"
LIBRARY_FILE = DATA_DIR / "library.json"
SETTINGS_FILE = DATA_DIR / "settings.json"
PROFILES_DIR = DATA_DIR / "profiles"
LOG_DIR = DATA_DIR / "logs"
RESHADE_CACHE_DIR = DATA_DIR / "cache" / "reshade"
OFFICIAL_RESHADE_DIR = DATA_DIR / "reshade"

# Parallax's own in-game panel (ReShade add-on, built from addon/ParallaxPanel.cpp)
PANEL_ADDON = Path(__file__).resolve().parent / "payload" / "Parallax.addon64"

MANIFEST_NAME = ".parallax-manifest.json"
BACKUP_DIR_NAME = ".parallax-backup"


def ensure_data_dirs() -> None:
    for d in (DATA_DIR, PROFILES_DIR, LOG_DIR, RESHADE_CACHE_DIR):
        d.mkdir(parents=True, exist_ok=True)
