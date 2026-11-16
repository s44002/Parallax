"""A file locked during cleanup must stay tracked in the manifest so a later cleanup can finish."""
import shutil
import tempfile
from pathlib import Path

from parallax import actions, injector, paths
from parallax.library import MODE_SESSION, Game, Library


def test_locked_file_is_retried():
    tmp = Path(tempfile.mkdtemp(prefix="parallax-lock-"))
    try:
        paths.PROFILES_DIR = tmp / "profiles"
        paths.LOG_DIR = tmp / "logs"
        game_dir = tmp / "Game"
        game_dir.mkdir()
        exe = game_dir / "LockGame.exe"
        exe.write_bytes(b"MZ")
        game = Library(file=tmp / "library.json").add(Game(id="", name="Lock Game", game_exe=str(exe)))
        injector.install(game, MODE_SESSION, owner_pid=None)
        (game_dir / "ReShade.log").write_text("main")
        (game_dir / "ReShade.log1").write_text("helper")

        held = open(game_dir / "dxgi.dll", "rb")  # Windows refuses to delete an open file, like a loaded DLL
        try:
            injector.remove(game)
            raise AssertionError("expected InjectError for the locked file")
        except injector.InjectError as exc:
            print("locked:", exc)
        finally:
            held.close()

        manifest = injector.read_manifest(game_dir)
        assert manifest and manifest["files"] == ["dxgi.dll"], manifest
        assert sorted(p.name for p in paths.LOG_DIR.iterdir()) == ["lock-game-ReShade.log", "lock-game-ReShade.log1"]

        assert actions.repair_stale_sessions([game]) == [game.id]
        assert sorted(p.name for p in game_dir.iterdir()) == ["LockGame.exe"], list(game_dir.iterdir())
        print("locked-file cleanup OK")
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


if __name__ == "__main__":
    test_locked_file_is_retried()
