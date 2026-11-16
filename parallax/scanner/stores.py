import json
import logging
import re
import string
import urllib.parse
import winreg
from dataclasses import dataclass
from pathlib import Path

log = logging.getLogger(__name__)


@dataclass
class Found:
    name: str
    source: str
    install_dir: Path
    preferred_exe: Path | None = None
    launch: str = ""


def _reg_value(root, key: str, value: str) -> str | None:
    try:
        with winreg.OpenKey(root, key) as k:
            return str(winreg.QueryValueEx(k, value)[0])
    except OSError:
        return None


def _reg_subkeys(root, key: str):
    try:
        with winreg.OpenKey(root, key) as k:
            i = 0
            while True:
                try:
                    yield winreg.EnumKey(k, i)
                except OSError:
                    return
                i += 1
    except OSError:
        return


def fixed_drives() -> list[Path]:
    return [Path(f"{d}:\\") for d in string.ascii_uppercase if Path(f"{d}:\\").exists()]


# ---------- Steam ----------
STEAM_SKIP = re.compile(r"redistributable|proton|steamvr|steam linux runtime|soundtrack|\bost\b|dedicated server|sdk", re.I)


def _vdf_pairs(text: str) -> dict[str, str]:
    return {k.lower(): v for k, v in re.findall(r'"([^"]+)"\s+"([^"]*)"', text)}


def scan_steam() -> list[Found]:
    steam = _reg_value(winreg.HKEY_LOCAL_MACHINE, r"SOFTWARE\WOW6432Node\Valve\Steam", "InstallPath") or _reg_value(
        winreg.HKEY_CURRENT_USER, r"Software\Valve\Steam", "SteamPath"
    )
    if not steam:
        return []
    libraries = {Path(steam)}
    vdf = Path(steam) / "steamapps" / "libraryfolders.vdf"
    if vdf.exists():
        text = vdf.read_text(encoding="utf-8", errors="ignore")
        libraries.update(Path(p.replace("\\\\", "\\")) for p in re.findall(r'"path"\s+"([^"]+)"', text))
    found = []
    for lib in libraries:
        for acf in (lib / "steamapps").glob("appmanifest_*.acf"):
            pairs = _vdf_pairs(acf.read_text(encoding="utf-8", errors="ignore"))
            name, appid, installdir = pairs.get("name", ""), pairs.get("appid", ""), pairs.get("installdir", "")
            game_dir = lib / "steamapps" / "common" / installdir
            if not installdir or STEAM_SKIP.search(name) or not game_dir.exists():
                continue
            found.append(Found(name, "Steam", game_dir, launch=f"steam://rungameid/{appid}"))
    return found


# ---------- Epic ----------
def scan_epic() -> list[Found]:
    manifests = Path(r"C:\ProgramData\Epic\EpicGamesLauncher\Data\Manifests")
    found = []
    for item in manifests.glob("*.item"):
        try:
            data = json.loads(item.read_text(encoding="utf-8"))
        except (OSError, json.JSONDecodeError):
            continue
        install = Path(data.get("InstallLocation", ""))
        if not install.exists() or data.get("bIsApplication") is False:
            continue
        exe = install / data.get("LaunchExecutable", "") if data.get("LaunchExecutable") else None
        app_id = ":".join(data.get(k, "") for k in ("CatalogNamespace", "CatalogItemId", "AppName"))
        launch = f"com.epicgames.launcher://apps/{urllib.parse.quote(app_id, safe='')}?action=launch&silent=true"
        found.append(Found(data.get("DisplayName", install.name), "Epic", install, exe, launch))
    return found


# ---------- GOG ----------
def scan_gog() -> list[Found]:
    base = r"SOFTWARE\WOW6432Node\GOG.com\Games"
    found = []
    for sub in _reg_subkeys(winreg.HKEY_LOCAL_MACHINE, base):
        key = f"{base}\\{sub}"
        path = _reg_value(winreg.HKEY_LOCAL_MACHINE, key, "path")
        exe = _reg_value(winreg.HKEY_LOCAL_MACHINE, key, "exe")
        if not path or not exe or _reg_value(winreg.HKEY_LOCAL_MACHINE, key, "dependsOn"):
            continue
        name = _reg_value(winreg.HKEY_LOCAL_MACHINE, key, "gameName") or Path(path).name
        found.append(Found(name, "GOG", Path(path), Path(exe)))
    return found


# ---------- Xbox / Microsoft Store ----------
XBOX_SKIP = {"gamesave", "minecraft launcher"}


def _xbox_roots() -> list[Path]:
    roots = []
    for drive in fixed_drives():
        marker = drive / ".GamingRoot"
        if marker.exists():
            raw = marker.read_bytes()[8:]
            folder = raw.decode("utf-16-le", errors="ignore").strip("\0").strip()
            if folder:
                roots.append(drive / folder)
        elif (drive / "XboxGames").exists():
            roots.append(drive / "XboxGames")
    return roots


def scan_xbox() -> list[Found]:
    found = []
    for root in _xbox_roots():
        if not root.exists():
            continue
        for game_dir in root.iterdir():
            if not game_dir.is_dir() or game_dir.name.lower() in XBOX_SKIP:
                continue
            content = game_dir / "Content"
            found.append(Found(game_dir.name, "Xbox", content if content.exists() else game_dir))
    return found


# ---------- Ubisoft Connect ----------
def scan_ubisoft() -> list[Found]:
    base = r"SOFTWARE\WOW6432Node\Ubisoft\Launcher\Installs"
    found = []
    for game_id in _reg_subkeys(winreg.HKEY_LOCAL_MACHINE, base):
        path = _reg_value(winreg.HKEY_LOCAL_MACHINE, f"{base}\\{game_id}", "InstallDir")
        if path and Path(path).exists():
            found.append(Found(Path(path).name, "Ubisoft", Path(path), launch=f"uplay://launch/{game_id}/0"))
    return found


# ---------- Custom folders ----------
def scan_custom(folders: list[str]) -> list[Found]:
    found = []
    for folder in folders:
        root = Path(folder)
        if not root.is_dir():
            continue
        for game_dir in sorted(p for p in root.iterdir() if p.is_dir()):
            found.append(Found(game_dir.name, "Custom", game_dir))
    return found


SCANNERS = {
    "Steam": scan_steam,
    "Epic": scan_epic,
    "GOG": scan_gog,
    "Xbox": scan_xbox,
    "Ubisoft": scan_ubisoft,
}
