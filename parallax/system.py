import ctypes
import json
import logging
import logging.handlers
import subprocess
import sys
from ctypes import wintypes
from pathlib import Path

from . import APP_NAME, paths

log = logging.getLogger(__name__)


def setup_logging() -> None:
    paths.ensure_data_dirs()
    handler = logging.handlers.RotatingFileHandler(paths.LOG_DIR / "parallax.log", maxBytes=1_000_000, backupCount=3, encoding="utf-8")
    handler.setFormatter(logging.Formatter("%(asctime)s %(levelname)s %(name)s: %(message)s"))
    root = logging.getLogger()
    root.setLevel(logging.INFO)
    root.addHandler(handler)
    if sys.stderr is not None:
        root.addHandler(logging.StreamHandler())


def is_admin() -> bool:
    try:
        return bool(ctypes.windll.shell32.IsUserAnAdmin())
    except OSError:
        return False


def python_gui_exe() -> str:
    """pythonw.exe next to the running interpreter, so elevated helpers and shortcuts open no console."""
    exe = Path(sys.executable)
    pythonw = exe.with_name("pythonw.exe")
    return str(pythonw if pythonw.exists() else exe)


def run_elevated(args: list[str], wait: bool = True) -> int:
    """Re-run `python -m parallax <args>` with UAC elevation."""
    params = subprocess.list2cmdline(["-m", "parallax", *args])
    ps = (
        f"$p = Start-Process -FilePath '{python_gui_exe()}' -ArgumentList '{params.replace(chr(39), chr(39) * 2)}' "
        f"-Verb RunAs -PassThru{' -Wait' if wait else ''}; if ($p) {{ exit $p.ExitCode }}"
    )
    result = subprocess.run(["powershell.exe", "-NoProfile", "-Command", ps], creationflags=subprocess.CREATE_NO_WINDOW)
    return result.returncode


def message_box(text: str, title: str = APP_NAME, error: bool = False) -> None:
    flags = 0x10 if error else 0x40
    ctypes.windll.user32.MessageBoxW(None, text, title, flags)


def desktop_dir() -> Path:
    """Real Desktop path, including OneDrive redirection."""
    buf = ctypes.create_unicode_buffer(wintypes.MAX_PATH)
    ctypes.windll.shell32.SHGetFolderPathW(None, 0x0010, None, 0, buf)
    return Path(buf.value)


def create_shortcut(lnk: Path, target: str, arguments: str, working_dir: str, icon: str, description: str) -> None:
    def q(s: str) -> str:
        return s.replace("'", "''")

    ps = (
        "$s = (New-Object -ComObject WScript.Shell).CreateShortcut('{lnk}');"
        "$s.TargetPath = '{target}'; $s.Arguments = '{args}'; $s.WorkingDirectory = '{wd}';"
        "$s.IconLocation = '{icon}'; $s.Description = '{desc}'; $s.Save()"
    ).format(lnk=q(str(lnk)), target=q(target), args=q(arguments), wd=q(working_dir), icon=q(icon), desc=q(description))
    subprocess.run(["powershell.exe", "-NoProfile", "-Command", ps], check=True, creationflags=subprocess.CREATE_NO_WINDOW)


def safe_filename(name: str) -> str:
    return "".join(c for c in name if c not in '<>:"/\\|?*').strip() or "Game"


def load_settings() -> dict:
    defaults = {"custom_folders": []}
    if paths.SETTINGS_FILE.exists():
        try:
            defaults.update(json.loads(paths.SETTINGS_FILE.read_text(encoding="utf-8")))
        except json.JSONDecodeError:
            log.warning("settings.json is corrupt; using defaults")
    return defaults


def save_settings(settings: dict) -> None:
    paths.ensure_data_dirs()
    paths.SETTINGS_FILE.write_text(json.dumps(settings, indent=2), encoding="utf-8")
