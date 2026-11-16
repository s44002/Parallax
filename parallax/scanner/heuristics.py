import math
import os
import re
from dataclasses import dataclass
from pathlib import Path

from .. import pe

EXCLUDED_EXE = re.compile(
    r"unins|uninstall|setup|install|redist|vcredist|vc_redist|dxsetup|directx|dotnet|ndp\d|"
    r"crash|crs-|report|prereq|easyanticheat|eac_|battleye|beservice|be_service|helper|"
    r"updater|update|patch|cefprocess|cefsharp|webhelper|quicksfv|language\.?changer|"
    r"unitycrashhandler|ue4prereq|epicwebhelper|overlay|activation|register|touchup|"
    r"benchmark|editor|server|dedicated|config(ur)?|settings|launcherpatcher|7z|unrar",
    re.IGNORECASE,
)
EXCLUDED_DIRS = {
    "_redist", "redist", "_commonredist", "commonredist", "directx", "dotnet", "vcredist",
    "easyanticheat", "battleye", "support", "__installer", "installer", "thirdparty",
    "prereqs", "prerequisites", "tools", "crashreportclient", "steamworks shared",
}
MAX_DEPTH = 6
MIN_SIZE = 1_000_000


@dataclass
class ExeChoice:
    game_exe: Path
    launch_exe: Path
    score: float
    api: str


def _tokens(text: str) -> set[str]:
    return {t for t in re.split(r"[^a-z0-9]+", text.lower()) if len(t) > 1}


def _walk_exes(root: Path):
    base = len(root.parts)
    for dirpath, dirnames, filenames in os.walk(root):
        depth = len(Path(dirpath).parts) - base
        dirnames[:] = [d for d in dirnames if d.lower() not in EXCLUDED_DIRS and not d.startswith(".")]
        if depth >= MAX_DEPTH:
            dirnames[:] = []
        for f in filenames:
            if f.lower().endswith(".exe") and not EXCLUDED_EXE.search(f):
                yield Path(dirpath) / f


def _score(exe: Path, root: Path, info: pe.PeInfo, size: int) -> float:
    score = math.log10(max(size, 1)) * 6
    name = exe.name.lower()
    if name.endswith("-win64-shipping.exe"):
        score += 50
    if info.graphics_api in pe.SUPPORTED_APIS:
        score += 30
    elif info.graphics_api != pe.API_UNKNOWN:
        score += 15
    if (exe.parent / "UnityPlayer.dll").exists():
        score += 20
    if not info.is_64bit:
        score -= 40
    overlap = _tokens(exe.stem) & _tokens(root.name)
    score += 8 * len(overlap)
    depth = len(exe.parts) - len(root.parts) - 1
    if not name.endswith("-win64-shipping.exe"):
        score -= depth * 3
    if "launcher" in name:
        score -= 25
    # Tie-break variants like ACValhalla.exe vs ACValhalla_Plus.exe toward the plain name.
    score -= len(exe.stem) * 0.3
    return score


def graphics_api_for(exe: Path, info: pe.PeInfo) -> str:
    """Unity keeps its renderer imports in UnityPlayer.dll rather than the game exe."""
    api = info.graphics_api
    unity = exe.parent / "UnityPlayer.dll"
    if api == pe.API_UNKNOWN and unity.exists():
        # UnityPlayer statically links OpenGL as a fallback but loads D3D11 (the Windows default) at runtime.
        uinfo = pe.read_pe(unity)
        api = uinfo.graphics_api if uinfo and uinfo.graphics_api in pe.SUPPORTED_APIS else pe.API_DXGI
    return api


def pick_game_exe(root: Path) -> ExeChoice | None:
    """Best guess at the real game executable inside an install folder that has no store metadata."""
    best: ExeChoice | None = None
    for exe in _walk_exes(root):
        try:
            size = exe.stat().st_size
        except OSError:
            continue
        if size < MIN_SIZE:
            continue
        info = pe.read_pe(exe)
        if info is None:
            continue
        score = _score(exe, root, info, size)
        if best is None or score > best.score:
            best = ExeChoice(game_exe=exe, launch_exe=exe, score=score, api=graphics_api_for(exe, info))

    if best and best.game_exe.name.lower().endswith("-win64-shipping.exe"):
        best.launch_exe = _unreal_bootstrap(root, best.game_exe) or best.game_exe
    return best


def _unreal_bootstrap(root: Path, shipping: Path) -> Path | None:
    """Unreal games ship a small root .exe that starts <Project>/Binaries/Win64/<Name>-Win64-Shipping.exe."""
    stem = shipping.name[: -len("-Win64-Shipping.exe")].lower()
    for candidate in root.glob("*.exe"):
        if candidate.stem.lower() == stem or candidate.stem.lower() in stem or stem in candidate.stem.lower():
            if not EXCLUDED_EXE.search(candidate.name):
                return candidate
    return None


def resolve_in_dir(root: Path, preferred: Path | None = None) -> ExeChoice | None:
    """Use a store-provided exe when it looks like the game, otherwise fall back to scoring the folder."""
    if preferred and preferred.exists():
        info = pe.read_pe(preferred)
        if info:
            if "-win64-shipping" not in preferred.name.lower():
                shipping = next(root.glob("**/Binaries/Win64/*-Win64-Shipping.exe"), None)
                if shipping:
                    sinfo = pe.read_pe(shipping)
                    return ExeChoice(shipping, preferred, 100, sinfo.graphics_api if sinfo else pe.API_UNKNOWN)
            return ExeChoice(preferred, preferred, 100, graphics_api_for(preferred, info))
    return pick_game_exe(root)
