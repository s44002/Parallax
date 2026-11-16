"""Full play() session against a stand-in 'game' (a copy of ping.exe that exits after ~5 s)."""
import shutil
import tempfile
import time
from pathlib import Path

from parallax import paths, runner
from parallax.library import Game, Library


def test_session():
    tmp = Path(tempfile.mkdtemp(prefix="parallax-run-"))
    try:
        paths.PROFILES_DIR = tmp / "profiles"
        game_dir = tmp / "PingGame"
        game_dir.mkdir()
        exe = game_dir / "PingGame.exe"
        shutil.copyfile(r"C:\Windows\System32\PING.EXE", exe)

        library = Library(file=tmp / "library.json")
        game = library.add(Game(id="", name="Ping Game", game_exe=str(exe), launch_args="-n 6 127.0.0.1",
                                start_timeout=20, restart_grace=3))
        seen = []
        start = time.monotonic()
        runner.play(game, status=lambda m: (seen.append(m), print("  status:", m)))
        elapsed = time.monotonic() - start

        assert any("running in 3D" in m for m in seen), seen
        assert {p.name for p in game_dir.iterdir()} == {"PingGame.exe"}, list(game_dir.iterdir())
        assert elapsed > 5, elapsed
        print(f"session OK in {elapsed:.1f}s")
    finally:
        time.sleep(1)
        shutil.rmtree(tmp, ignore_errors=True)


if __name__ == "__main__":
    test_session()
