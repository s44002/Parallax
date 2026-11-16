"""Steam artwork lookup + cache, served to the UI from a tiny localhost HTTP server."""
import functools
import http.server
import json
import logging
import re
import threading
import urllib.parse
from concurrent.futures import ThreadPoolExecutor
import urllib.request
from pathlib import Path

from . import paths

log = logging.getLogger(__name__)

ART_DIR = paths.DATA_DIR / "art"
INDEX_FILE = ART_DIR / "index.json"
ASSET_BASE = "https://shared.akamai.steamstatic.com/store_item_assets/"
KINDS = {
    "cover": ("library_capsule_2x", "library_capsule"),
    "hero": ("library_hero", "library_hero_2x"),
    "logo": ("library_logo", "library_logo_2x"),
}
_lock = threading.Lock()
_server_port: int | None = None


def _get_json(url: str) -> dict:
    req = urllib.request.Request(url, headers={"User-Agent": "Parallax/0.1"})
    with urllib.request.urlopen(req, timeout=15) as resp:
        return json.load(resp)


def _load_index() -> dict:
    if INDEX_FILE.exists():
        try:
            return json.loads(INDEX_FILE.read_text(encoding="utf-8"))
        except json.JSONDecodeError:
            pass
    return {}


def _save_index(index: dict) -> None:
    ART_DIR.mkdir(parents=True, exist_ok=True)
    INDEX_FILE.write_text(json.dumps(index, indent=2), encoding="utf-8")


def _clean_name(name: str) -> str:
    name = re.sub(r"[™®©]", "", name)
    return re.sub(r"\s+", " ", name).strip()


def find_appid(name: str, launch: str = "") -> int | None:
    m = re.match(r"steam://rungameid/(\d+)", launch or "")
    if m:
        return int(m.group(1))
    query = urllib.parse.quote(_clean_name(name))
    try:
        items = _get_json(f"https://store.steampowered.com/api/storesearch/?term={query}&cc=us&l=en").get("items", [])
    except Exception as exc:
        log.info("Steam search failed for %s: %s", name, exc)
        return None
    wanted = re.sub(r"[^a-z0-9]", "", _clean_name(name).lower())
    for item in items:
        if re.sub(r"[^a-z0-9]", "", item["name"].lower()).startswith(wanted[:12]):
            return int(item["id"])
    return int(items[0]["id"]) if items else None


def _asset_urls(appid: int) -> dict[str, str]:
    q = {"ids": [{"appid": appid}], "context": {"language": "english", "country_code": "US"},
         "data_request": {"include_assets": True}}
    data = _get_json("https://api.steampowered.com/IStoreBrowseService/GetItems/v1/?input_json=" + urllib.parse.quote(json.dumps(q)))
    items = data.get("response", {}).get("store_items", [])
    assets = items[0].get("assets", {}) if items else {}
    fmt = assets.get("asset_url_format")
    urls = {}
    if fmt:
        for kind, keys in KINDS.items():
            filename = next((assets[k] for k in keys if assets.get(k)), None)
            if filename:
                urls[kind] = ASSET_BASE + fmt.replace("${FILENAME}", filename)
    return urls


def _download(url: str, dest: Path) -> bool:
    try:
        req = urllib.request.Request(url, headers={"User-Agent": "Parallax/0.1"})
        with urllib.request.urlopen(req, timeout=30) as resp:
            dest.write_bytes(resp.read())
        return True
    except Exception as exc:
        log.info("Art download failed %s: %s", url, exc)
        return False


def ensure_art(game_id: str, name: str, launch: str = "") -> dict[str, str]:
    """Return {kind: local filename} for a game, fetching from Steam on first use."""
    with _lock:
        index = _load_index()
        entry = index.get(game_id)
    if entry is not None:
        return entry.get("files", {})

    files: dict[str, str] = {}
    appid = find_appid(name, launch)
    if appid:
        try:
            urls = _asset_urls(appid)
        except Exception as exc:
            log.info("Asset lookup failed for %s: %s", appid, exc)
            urls = {}
        ART_DIR.mkdir(parents=True, exist_ok=True)

        def fetch(item):
            kind, url = item
            ext = Path(urllib.parse.urlparse(url).path).suffix or ".jpg"
            filename = f"{appid}_{kind}{ext}"
            ok = (ART_DIR / filename).exists() or _download(url, ART_DIR / filename)
            return kind, filename if ok else None

        with ThreadPoolExecutor(max_workers=3) as pool:
            for kind, filename in pool.map(fetch, urls.items()):
                if filename:
                    files[kind] = filename
    if files:
        # Empty results are not cached, so a network hiccup is retried on the next launch.
        with _lock:
            index = _load_index()
            index[game_id] = {"appid": appid, "files": files}
            _save_index(index)
    return files


def forget(game_id: str) -> None:
    with _lock:
        index = _load_index()
        if index.pop(game_id, None) is not None:
            _save_index(index)


class _QuietHandler(http.server.SimpleHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def end_headers(self):
        self.send_header("Cache-Control", "max-age=86400")
        self.send_header("Access-Control-Allow-Origin", "*")
        super().end_headers()


def start_server() -> int:
    global _server_port
    if _server_port:
        return _server_port
    ART_DIR.mkdir(parents=True, exist_ok=True)
    handler = functools.partial(_QuietHandler, directory=str(ART_DIR))
    server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), handler)
    _server_port = server.server_address[1]
    threading.Thread(target=server.serve_forever, daemon=True, name="art-server").start()
    return _server_port


def url_for(filename: str | None) -> str | None:
    if not filename or not _server_port:
        return None
    return f"http://127.0.0.1:{_server_port}/{urllib.parse.quote(filename)}"
