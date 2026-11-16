"""Official ReShade (full add-on build) from reshade.me, used instead of Lenovo's UI-less build."""
import logging
import re
import shutil
import subprocess
import tempfile
import threading
import urllib.request
import zipfile
from pathlib import Path

from . import paths

log = logging.getLogger(__name__)

SITE = "https://reshade.me"
# reshade.me signs its installer with a self-signed certificate, so the chain never validates;
# the pinned thumbprint is what proves the download is genuine.
SIGNER_THUMBPRINTS = {"589690208A5E52FB96980C4A6698F50ACD47C49F"}
_SETUP_RE = re.compile(r'href="(/downloads/ReShade_Setup_(\d+\.\d+\.\d+)_Addon\.exe)"')
_lock = threading.Lock()


class ReShadeError(RuntimeError):
    pass


def _version_key(version: str) -> tuple[int, ...]:
    return tuple(int(p) for p in version.split("."))


def installed_versions() -> list[str]:
    if not paths.OFFICIAL_RESHADE_DIR.exists():
        return []
    found = [d.name for d in paths.OFFICIAL_RESHADE_DIR.iterdir() if (d / "ReShade64.dll").exists()]
    return sorted(found, key=_version_key, reverse=True)


def cached_dll() -> Path | None:
    versions = installed_versions()
    return paths.OFFICIAL_RESHADE_DIR / versions[0] / "ReShade64.dll" if versions else None


def latest_release() -> tuple[str, str]:
    req = urllib.request.Request(SITE, headers={"User-Agent": "Parallax"})
    with urllib.request.urlopen(req, timeout=15) as resp:
        html = resp.read().decode("utf-8", errors="ignore")
    match = _SETUP_RE.search(html)
    if not match:
        raise ReShadeError("Could not find the ReShade add-on build on reshade.me")
    return match.group(2), SITE + match.group(1)


def _signer_thumbprint(path: Path) -> str:
    script = (
        f"$s = Get-AuthenticodeSignature -LiteralPath '{path}'; "
        "if ($s.Status -in 'Valid','UnknownError') { $s.SignerCertificate.Thumbprint }"
    )
    out = subprocess.run(
        ["powershell.exe", "-NoProfile", "-NonInteractive", "-Command", script],
        capture_output=True, text=True, timeout=60, creationflags=subprocess.CREATE_NO_WINDOW,
    )
    return out.stdout.strip().upper()


def download(version: str, url: str) -> Path:
    dest_dir = paths.OFFICIAL_RESHADE_DIR / version
    with tempfile.TemporaryDirectory() as tmp:
        setup = Path(tmp) / f"ReShade_Setup_{version}_Addon.exe"
        req = urllib.request.Request(url, headers={"User-Agent": "Parallax"})
        with urllib.request.urlopen(req, timeout=60) as resp, open(setup, "wb") as fh:
            shutil.copyfileobj(resp, fh)
        thumbprint = _signer_thumbprint(setup)
        if thumbprint not in SIGNER_THUMBPRINTS:
            raise ReShadeError(f"ReShade {version} download is not signed by reshade.me (signer {thumbprint or 'none'})")
        staging = Path(tmp) / "out"
        with zipfile.ZipFile(setup) as archive:
            archive.extract("ReShade64.dll", staging)
        dest_dir.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(staging / "ReShade64.dll", dest_dir / "ReShade64.dll")
    log.info("Installed official ReShade %s", version)
    return dest_dir / "ReShade64.dll"


def ensure_latest() -> Path:
    """Download the newest add-on build if needed; offline, fall back to whatever is cached."""
    with _lock:
        try:
            version, url = latest_release()
        except OSError as exc:
            cached = cached_dll()
            if cached:
                return cached
            raise ReShadeError(f"Could not reach reshade.me: {exc}") from exc
        dll = paths.OFFICIAL_RESHADE_DIR / version / "ReShade64.dll"
        return dll if dll.exists() else download(version, url)


def ensure_in_background() -> None:
    def run():
        try:
            ensure_latest()
        except Exception as exc:
            log.warning("Official ReShade not updated: %s", exc)

    threading.Thread(target=run, daemon=True).start()
