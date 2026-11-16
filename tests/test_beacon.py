"""The hidden window must be discoverable exactly the way GameBridge looks for it (FindWindowA by title)."""
import ctypes

from parallax.beacon import _CLASS_NAME, GAME_ENGINE_TITLE, EngineBeacon, user32


def find_like_gamebridge() -> bool:
    return bool(ctypes.windll.user32.FindWindowA(None, GAME_ENGINE_TITLE.encode("ascii")))


def test_beacon():
    with EngineBeacon() as beacon:
        hwnd = beacon._hwnd
        assert find_like_gamebridge(), "FindWindowA by title should see the beacon"
        assert user32.FindWindowW(_CLASS_NAME, GAME_ENGINE_TITLE)
    assert not user32.IsWindow(hwnd), "beacon window should be destroyed after stop()"
    print("beacon OK")


if __name__ == "__main__":
    test_beacon()
