"""Exercise the pywebview API end to end against a temp library (real scan + real Steam artwork)."""
import shutil
import tempfile
import time
from pathlib import Path

from parallax import art, paths


def test_api():
    tmp = Path(tempfile.mkdtemp(prefix="parallax-api-"))
    try:
        paths.LIBRARY_FILE = tmp / "library.json"
        paths.PROFILES_DIR = tmp / "profiles"
        paths.SETTINGS_FILE = tmp / "settings.json"
        art.ART_DIR = tmp / "art"
        art.INDEX_FILE = art.ART_DIR / "index.json"
        art.start_server()

        from parallax.library import Library
        from parallax.webui import api as api_mod

        api_mod.Library = lambda: Library(file=paths.LIBRARY_FILE)
        api = api_mod.Api()
        boot = api.bootstrap()
        assert boot["lenovoInstalled"] and boot["presets"][0]["id"] == "Default"
        print("boe service running:", boot["boeService"], "| hotkeys:", len(boot["hotkeys"]))

        results = api.scan([r"C:\Game-lib-ext"])
        print("scan:", [(r["name"], r["graphicsApi"], r["supported"]) for r in results])
        ds2 = next(r for r in results if "DEATH STRANDING" in r["name"])
        added = api.add_scanned([ds2["index"]])
        game_id = added[0]["id"]

        for _ in range(40):
            if game_id in art._load_index():
                break
            time.sleep(0.5)
        game = next(g for g in api.get_games() if g["id"] == game_id)
        print("art:", game["art"])
        assert game["art"].get("cover"), "expected Steam cover art for DS2"

        import urllib.request
        with urllib.request.urlopen(game["art"]["cover"]) as resp:
            assert resp.status == 200 and len(resp.read()) > 10_000

        assert api.set_tuning(game_id, 61.0, 28.0)["ok"]
        game = next(g for g in api.get_games() if g["id"] == game_id)
        assert round(game["depth"]) == 61 and round(game["popout"]) == 28, (game["depth"], game["popout"])
        print("status:", api.get_status())
        print("webui API OK")
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


if __name__ == "__main__":
    test_api()
