"""Install/remove round-trip against a throwaway game folder; never touches real games."""
import shutil
import tempfile
from pathlib import Path

from parallax import injector, lenovo, paths
from parallax.library import MODE_SESSION, Game, Library


def test_round_trip(monkeypatch=None):
    tmp = Path(tempfile.mkdtemp(prefix="parallax-test-"))
    try:
        paths.PROFILES_DIR = tmp / "profiles"
        game_dir = tmp / "FakeGame" / "bin"
        game_dir.mkdir(parents=True)
        exe = game_dir / "FakeGame.exe"
        exe.write_bytes(b"MZ")
        (game_dir / "dxgi.dll").write_bytes(b"someone else's mod")

        library = Library(file=tmp / "library.json")
        game = library.add(Game(id="", name="Fake Game", game_exe=str(exe), template="ds"))
        assert (game.profile_dir / "ReShadePreset.ini").exists()
        ini = (game.profile_dir / "ReShade.ini").read_text()
        assert str(paths.RESHADE_CACHE_DIR) in ini and "EffectSearchPaths=.\\" in ini

        injector.install(game, MODE_SESSION)
        expected = {"GameBridge.addon", "SuperDepth3D.fx", "boe_ET_Predict.dll", "Runtime_BOE_18NBSDK_ETDX.dll",
                    "Hotkey.ini", "dxgi.dll", *lenovo.PROFILE_FILES}
        pl = lenovo.payload()
        if injector._reshade_dll(pl) != pl.reshade_dll:
            expected.add(paths.PANEL_ADDON.name)  # Parallax panel rides along with official ReShade
        present = {p.name for p in game_dir.iterdir()}
        assert expected <= present, expected - present
        assert (game_dir / "dxgi.dll").stat().st_size > 1_000_000, "ReShade should replace the old dxgi.dll"
        assert injector.installed_mode(game) == MODE_SESSION

        preset = game_dir / "ReShadePreset.ini"
        preset.write_text(preset.read_text().replace("Divergence=", "Divergence=77.000000\n;old ") )
        injector.remove(game, sync=True)

        assert {p.name for p in game_dir.iterdir()} == {"FakeGame.exe", "dxgi.dll"}
        assert (game_dir / "dxgi.dll").read_bytes() == b"someone else's mod"
        assert "Divergence=77.000000" in (game.profile_dir / "ReShadePreset.ini").read_text()
        print("injector round trip OK")
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


if __name__ == "__main__":
    test_round_trip()
