import json
import re
import shutil
from dataclasses import asdict, dataclass, field, fields
from pathlib import Path

from . import lenovo, paths

MODE_SESSION = "session"
MODE_PERMANENT = "permanent"
PROXY_CHOICES = ("dxgi.dll", "d3d11.dll")


@dataclass
class Game:
    id: str
    name: str
    game_exe: str
    launch: str = ""
    launch_args: str = ""
    source: str = "manual"
    template: str = "Default"
    proxy_dll: str = "dxgi.dll"
    mode: str = MODE_SESSION
    graphics_api: str = "Unknown"
    anticheat: list[str] = field(default_factory=list)
    start_timeout: int = 300
    restart_grace: int = 20

    @property
    def game_dir(self) -> Path:
        return Path(self.game_exe).parent

    @property
    def process_name(self) -> str:
        return Path(self.game_exe).name

    @property
    def launch_target(self) -> str:
        return self.launch or self.game_exe

    @property
    def profile_dir(self) -> Path:
        return paths.PROFILES_DIR / self.id

    @classmethod
    def from_dict(cls, data: dict) -> "Game":
        known = {f.name for f in fields(cls)}
        return cls(**{k: v for k, v in data.items() if k in known})


def slugify(text: str) -> str:
    slug = re.sub(r"[^a-z0-9]+", "-", text.lower()).strip("-")
    return slug or "game"


class Library:
    def __init__(self, file: Path = paths.LIBRARY_FILE):
        self.file = file
        self.games: dict[str, Game] = {}
        self.load()

    def load(self) -> None:
        self.games = {}
        if self.file.exists():
            data = json.loads(self.file.read_text(encoding="utf-8"))
            for item in data.get("games", []):
                game = Game.from_dict(item)
                self.games[game.id] = game

    def save(self) -> None:
        self.file.parent.mkdir(parents=True, exist_ok=True)
        payload = {"games": [asdict(g) for g in sorted(self.games.values(), key=lambda g: g.name.lower())]}
        tmp = self.file.with_suffix(".tmp")
        tmp.write_text(json.dumps(payload, indent=2), encoding="utf-8")
        tmp.replace(self.file)

    def unique_id(self, name: str) -> str:
        base = slugify(name)
        candidate, n = base, 2
        while candidate in self.games:
            candidate = f"{base}-{n}"
            n += 1
        return candidate

    def find_by_exe(self, exe: str) -> Game | None:
        target = str(Path(exe)).lower()
        return next((g for g in self.games.values() if str(Path(g.game_exe)).lower() == target), None)

    def add(self, game: Game) -> Game:
        if not game.id or game.id in self.games:
            game.id = self.unique_id(game.name)
        self.games[game.id] = game
        create_profile(game)
        self.save()
        return game

    def update(self, game: Game) -> None:
        self.games[game.id] = game
        self.save()

    def remove(self, game_id: str, delete_profile: bool = True) -> None:
        game = self.games.pop(game_id, None)
        if game and delete_profile and game.profile_dir.exists():
            shutil.rmtree(game.profile_dir, ignore_errors=True)
        self.save()


# Plain Insert opens Parallax's own panel; ReShade's full menu moves to Shift+Insert.
# Lenovo ships Home (needs Fn on the Legion keyboard); earlier Parallax builds used plain Insert.
OVERLAY_KEY = "45,0,1,0"
_PREVIOUS_OVERLAY_KEYS = ("36,0,0,0", "45,0,0,0")


def patch_reshade_ini(path: Path) -> None:
    """Point ReShade at the copied files and move the overlay off Home, keeping user-chosen keys."""
    lines = path.read_text(encoding="utf-8", errors="ignore").splitlines()
    forced = {
        "GENERAL": {
            "IntermediateCachePath": str(paths.RESHADE_CACHE_DIR),
            "EffectSearchPaths": ".\\",
            "TextureSearchPaths": ".\\",
            "PresetPath": ".\\ReShadePreset.ini",
        },
        "INPUT": {"KeyOverlay": OVERLAY_KEY},
    }
    keep_if_customised = {"KeyOverlay": _PREVIOUS_OVERLAY_KEYS}
    seen = set()
    section = ""
    for i, line in enumerate(lines):
        stripped = line.strip()
        if stripped.startswith("[") and stripped.endswith("]"):
            section = stripped[1:-1].upper()
            continue
        if "=" not in line:
            continue
        key, value = (part.strip() for part in line.split("=", 1))
        wanted = forced.get(section, {})
        if key not in wanted:
            continue
        seen.add(key)
        if key in keep_if_customised and value not in ("", wanted[key], *keep_if_customised[key]):
            continue
        lines[i] = f"{key}={wanted[key]}"
    for section, values in forced.items():
        missing = [f"{k}={v}" for k, v in values.items() if k not in seen]
        if not missing:
            continue
        try:
            idx = lines.index(f"[{section}]") + 1
        except ValueError:
            lines += ["", f"[{section}]"]
            idx = len(lines)
        lines[idx:idx] = missing
    path.write_text("\n".join(lines) + "\n", encoding="utf-8")


# GameBridge only switches the panel to 3D (lens + eye-tracking camera) when SuperDepth3D is enabled and
# hands it a side-by-side pair in left/right order (the BOE weaver assigns views to the tracked eyes, so
# every Lenovo preset keeps Eye_Swap off). These values are pipeline plumbing, not taste: never kept.
PIPELINE_PRESET_VALUES = {"Stereoscopic_Mode": "0", "Depth_Map_View": "0", "Eye_Swap": "0"}
DEFAULT_3D_TECHNIQUE = "SuperDepth3D@SuperDepth3D.fx"


def sanitize_preset(path: Path) -> list[str]:
    """Undo settings that silently break GameBridge (3D effect off, non-SBS output, depth view left on).

    Returns the keys that were repaired so callers can log them.
    """
    if not path.exists():
        return []
    raw = path.read_text(encoding="utf-8", errors="ignore")
    had_bom = raw.startswith("﻿")
    lines = raw.lstrip("﻿").splitlines()
    fixed: list[str] = []
    technique = DEFAULT_3D_TECHNIQUE
    for line in lines:
        key, _, value = line.partition("=")
        if key.strip() == "TechniqueSorting":
            sd3d = [t.strip() for t in value.split(",") if t.strip().startswith("SuperDepth3D")]
            if sd3d:
                technique = sd3d[0]
    has_techniques = False
    for i, line in enumerate(lines):
        key, sep, value = line.partition("=")
        key = key.strip()
        if not sep:
            continue
        if key == "Techniques":
            has_techniques = True
            active = [t.strip() for t in value.split(",") if t.strip()]
            if not any(t.startswith("SuperDepth3D") for t in active):
                lines[i] = "Techniques=" + ",".join([technique, *active])
                fixed.append("Techniques")
        elif key in PIPELINE_PRESET_VALUES and value.strip() != PIPELINE_PRESET_VALUES[key]:
            lines[i] = f"{key}={PIPELINE_PRESET_VALUES[key]}"
            fixed.append(key)
    if not has_techniques:
        lines.insert(0, f"Techniques={technique}")
        fixed.append("Techniques")
    if fixed or had_bom:
        path.write_text("\n".join(lines) + "\n", encoding="utf-8")
    return fixed


def create_profile(game: Game, overwrite: bool = False) -> None:
    """Seed the game's profile folder from its Lenovo template preset."""
    paths.ensure_data_dirs()
    game.profile_dir.mkdir(parents=True, exist_ok=True)
    for name in lenovo.PROFILE_FILES:
        dest = game.profile_dir / name
        if dest.exists() and not overwrite:
            continue
        src = lenovo.preset_file(game.template, name)
        if src is None:
            if name == "EyePreDelay.ini":
                dest.write_text("Delay=70,1,0,0\n", encoding="utf-8")
            continue
        shutil.copyfile(src, dest)
    ini = game.profile_dir / "ReShade.ini"
    if ini.exists():
        patch_reshade_ini(ini)


def write_depth_popout(game: Game, depth: float, popout: float) -> None:
    """Inverse of read_depth_popout; keeps every other SuperDepth3D setting untouched."""
    preset = game.profile_dir / "ReShadePreset.ini"
    if not preset.exists():
        create_profile(game)
    values = {"Divergence": f"{max(0.0, min(100.0, depth)):.6f}",
              "Zero_Parallax_Distance": f"{max(0.0, min(100.0, popout)) / 400.0:.6f}"}
    lines = preset.read_text(encoding="utf-8", errors="ignore").splitlines()
    seen = set()
    for i, line in enumerate(lines):
        key = line.split("=", 1)[0].strip()
        if key in values:
            lines[i] = f"{key}={values[key]}"
            seen.add(key)
    lines += [f"{k}={v}" for k, v in values.items() if k not in seen]
    preset.write_text("\n".join(lines) + "\n", encoding="utf-8")


def read_depth_popout(game: Game) -> tuple[float | None, float | None]:
    """Depth = SuperDepth3D Divergence; pop-out uses Game Engine's scale (Zero_Parallax_Distance * 400)."""
    preset = game.profile_dir / "ReShadePreset.ini"
    depth = popout = None
    if preset.exists():
        for line in preset.read_text(encoding="utf-8", errors="ignore").splitlines():
            key, _, value = line.partition("=")
            try:
                if key.strip() == "Divergence":
                    depth = float(value)
                elif key.strip() == "Zero_Parallax_Distance":
                    popout = float(value) * 400.0
            except ValueError:
                pass
    return depth, popout
