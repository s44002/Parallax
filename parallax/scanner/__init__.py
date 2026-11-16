import logging
from dataclasses import dataclass, field
from pathlib import Path
from typing import Callable

from .. import lenovo, pe
from .heuristics import resolve_in_dir
from .stores import SCANNERS, Found, scan_custom

log = logging.getLogger(__name__)


@dataclass
class Candidate:
    name: str
    source: str
    install_dir: Path
    game_exe: Path
    launch: str
    graphics_api: str
    anticheat: list[str] = field(default_factory=list)
    preset: str | None = None

    @property
    def supported(self) -> bool:
        return self.graphics_api in pe.SUPPORTED_APIS or self.graphics_api == pe.API_UNKNOWN


def _resolve(found: Found) -> Candidate | None:
    choice = resolve_in_dir(found.install_dir, found.preferred_exe)
    if choice is None:
        return None
    launch = found.launch
    if not launch and choice.launch_exe != choice.game_exe:
        launch = str(choice.launch_exe)
    return Candidate(
        name=found.name,
        source=found.source,
        install_dir=found.install_dir,
        game_exe=choice.game_exe,
        launch=launch,
        graphics_api=choice.api,
        anticheat=pe.detect_anticheat(found.install_dir, max_depth=3),
        preset=lenovo.preset_for_exe(choice.game_exe),
    )


def scan_all(custom_folders: list[str], progress: Callable[[str], None] | None = None) -> list[Candidate]:
    progress = progress or (lambda _msg: None)
    found: list[Found] = []
    for name, scanner in SCANNERS.items():
        progress(f"Scanning {name}...")
        try:
            found.extend(scanner())
        except Exception:
            log.exception("%s scanner failed", name)
    progress("Scanning custom folders...")
    found.extend(scan_custom(custom_folders))

    candidates: list[Candidate] = []
    seen_dirs: set[str] = set()
    for f in found:
        key = str(f.install_dir.resolve()).lower()
        if key in seen_dirs:
            continue
        seen_dirs.add(key)
        progress(f"Inspecting {f.name}...")
        try:
            cand = _resolve(f)
        except Exception:
            log.exception("Failed to inspect %s", f.install_dir)
            continue
        if cand:
            candidates.append(cand)
    return sorted(candidates, key=lambda c: c.name.lower())
