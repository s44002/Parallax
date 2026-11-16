from dataclasses import dataclass
from pathlib import Path

from . import paths

PROFILE_FILES = ("ReShade.ini", "ReShadePreset.ini", "EyePreDelay.ini")

PRESET_NAMES = {
    "Default": "Default (generic starting point)",
    "ACOdyssey": "Assassin's Creed Odyssey",
    "APlagueTaleInnocence_x64": "A Plague Tale: Innocence",
    "Asphalt9_Steam_x64_rtl": "Asphalt 9 Legends",
    "AtomicHeart-Win64-Shipping": "Atomic Heart",
    "BrightMemoryInfinite-Win64-Shipping": "Bright Memory: Infinite",
    "Charrua_Soccer": "Charrua Soccer",
    "Chorus-Win64-Shipping": "Chorus",
    "Cyberpunk2077": "Cyberpunk 2077",
    "DarkSoulsIII": "Dark Souls III",
    "DarkSoulsRemastered": "Dark Souls Remastered",
    "Dishonored2": "Dishonored 2",
    "ds": "Death Stranding",
    "DyingLightGame_x64_rwdi": "Dying Light 2",
    "Fallout4": "Fallout 4",
    "FATAL_FRAME_MOBW": "Fatal Frame: Maiden of Black Water",
    "ForzaHorizon5": "Forza Horizon 5",
    "Ghostrunner-Win64-Shipping": "Ghostrunner",
    "Ghostrunner2-Win64-Shipping": "Ghostrunner 2",
    "GoWR": "God of War Ragnarok",
    "metro": "Metro: Last Light Redux",
    "MonsterHunterRise": "Monster Hunter Rise",
    "NIER_AUTOMATA": "NieR: Automata",
    "oriwotw": "Ori and the Will of the Wisps",
    "Palworld-Win64-Shipping": "Palworld",
    "sekiro": "Sekiro",
    "SGWContracts2": "Sniper Ghost Warrior Contracts 2",
    "SniperElite4_DX11": "Sniper Elite 4",
    "SOTTR": "Shadow of the Tomb Raider",
    "Talos2-Win64-Shipping": "The Talos Principle 2",
    "Tunic": "Tunic",
    "wukong": "Black Myth: Wukong",
    "YuanShen": "Genshin Impact",
}

# Executable stems whose Lenovo preset folder is named differently.
EXE_TO_PRESET = {
    "b1-win64-shipping": "wukong",
    "charrua soccer": "Charrua_Soccer",
    "nierautomata": "NIER_AUTOMATA",
    "genshinimpact": "YuanShen",
    "yuanshen": "YuanShen",
    # Same Decima engine and camera as the first game, so its tuned preset is the right start.
    "ds2": "ds",
}

HOTKEY_LABELS = {
    "KeyThreeD": "Toggle 3D",
    "KeyOverlay": "Lenovo's mini panel",
    "KeyDepthIncre": "Depth +",
    "KeyDepthDecre": "Depth -",
    "KeyPopoutIncre": "Pop-out +",
    "KeyPopoutDecre": "Pop-out -",
}


@dataclass
class Payload:
    reshade_dll: Path
    files: list[Path]


class LenovoMissing(RuntimeError):
    pass


def is_installed() -> bool:
    required = (
        paths.LENOVO_GAME_DLL / "ReShade64.dll",
        paths.LENOVO_GAME_DLL / "GameBridge.addon",
        paths.LENOVO_WEAVE_DIR / "Runtime_BOE_18NBSDK_ETDX.dll",
    )
    return all(p.exists() for p in required)


def hotkey_ini() -> Path:
    user = paths.LENOVO_USER_HOTKEY_INI
    if user.exists() and user.stat().st_size > 0:
        return user
    return paths.LENOVO_HOTKEY_INI


def payload() -> Payload:
    files = [
        paths.LENOVO_GAME_DLL / "GameBridge.addon",
        paths.LENOVO_GAME_DLL / "SuperDepth3D.fx",
        paths.LENOVO_WEAVE_DIR / "boe_ET_Predict.dll",
        paths.LENOVO_WEAVE_DIR / "Runtime_BOE_18NBSDK_ETDX.dll",
        hotkey_ini(),
    ]
    reshade = paths.LENOVO_GAME_DLL / "ReShade64.dll"
    missing = [str(p) for p in [reshade, *files] if not p.exists()]
    if missing:
        raise LenovoMissing("Lenovo 3D Studio files are missing:\n" + "\n".join(missing))
    return Payload(reshade_dll=reshade, files=files)


def list_presets() -> list[str]:
    names: set[str] = set()
    for root in (paths.LENOVO_CONFIG_DIR, paths.LENOVO_USER_CONFIG_DIR):
        if root.exists():
            names.update(d.name for d in root.iterdir() if d.is_dir())
    ordered = sorted(names - {"Default"}, key=lambda n: preset_label(n).lower())
    return ["Default", *ordered]


def preset_label(name: str) -> str:
    return PRESET_NAMES.get(name, name)


def preset_file(preset: str, filename: str) -> Path | None:
    """Resolve a preset file the way Game Engine does: user override first, then the shipped copy."""
    for root in (paths.LENOVO_USER_CONFIG_DIR, paths.LENOVO_CONFIG_DIR):
        candidate = root / preset / filename
        if candidate.exists():
            return candidate
    if preset != "Default":
        return preset_file("Default", filename)
    return None


def preset_for_exe(exe: str | Path) -> str | None:
    stem = Path(exe).stem.lower()
    if stem in EXE_TO_PRESET:
        return EXE_TO_PRESET[stem]
    for name in list_presets():
        if name.lower() == stem:
            return name
    return None


VK_NAMES = {36: "Home", 44: "PrintScreen", 45: "Insert"}


def _vk_label(vk: int) -> str:
    if 65 <= vk <= 90 or 48 <= vk <= 57:
        return chr(vk)
    return VK_NAMES.get(vk, f"VK{vk}")


def read_hotkeys() -> list[tuple[str, str]]:
    """Return (action, key combo) pairs from Game Engine's Hotkey.ini (format: vk,ctrl,shift,alt)."""
    ini = hotkey_ini()
    result = []
    if not ini.exists():
        return result
    for line in ini.read_text(encoding="utf-8", errors="ignore").splitlines():
        key, _, value = line.partition("=")
        parts = value.split(",")
        if key.strip() not in HOTKEY_LABELS or len(parts) < 4:
            continue
        vk, ctrl, shift, alt = (int(p or 0) for p in parts[:4])
        combo = "+".join([m for m, on in (("Ctrl", ctrl), ("Shift", shift), ("Alt", alt)) if on] + [_vk_label(vk)])
        result.append((HOTKEY_LABELS[key.strip()], combo))
    return result
