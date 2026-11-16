"""Invisible window titled like Lenovo Game Engine's main window.

Lenovo's GameBridge.addon calls FindWindowA for this title and forces the panel back to 2D when it
is missing ("is not start by gameengine so close 3d"). Owning a hidden top-level window with the same
title is all it checks for. Message-only windows are invisible to FindWindow, so this must be a real
(hidden) top-level window.
"""
import ctypes
import logging
import threading
from ctypes import wintypes

log = logging.getLogger(__name__)

GAME_ENGINE_TITLE = "GameEngine{6AB9DCA8-45B4-4875-A02A-9037BB37FBA1}"
_CLASS_NAME = "ParallaxGameEngineBeacon"
HELPER_CLASS_NAME = "ParallaxBeaconHelper"
WM_CLOSE, WM_DESTROY, WM_QUIT = 0x0010, 0x0002, 0x0012

user32 = ctypes.WinDLL("user32", use_last_error=True)
kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)
LRESULT = ctypes.c_ssize_t
WNDPROC = ctypes.WINFUNCTYPE(LRESULT, wintypes.HWND, wintypes.UINT, wintypes.WPARAM, wintypes.LPARAM)


class WNDCLASSW(ctypes.Structure):
    _fields_ = [
        ("style", wintypes.UINT), ("lpfnWndProc", WNDPROC), ("cbClsExtra", ctypes.c_int), ("cbWndExtra", ctypes.c_int),
        ("hInstance", wintypes.HINSTANCE), ("hIcon", wintypes.HICON), ("hCursor", wintypes.HANDLE),
        ("hbrBackground", wintypes.HBRUSH), ("lpszMenuName", wintypes.LPCWSTR), ("lpszClassName", wintypes.LPCWSTR),
    ]


user32.DefWindowProcW.argtypes = [wintypes.HWND, wintypes.UINT, wintypes.WPARAM, wintypes.LPARAM]
user32.DefWindowProcW.restype = LRESULT
user32.RegisterClassW.argtypes = [ctypes.POINTER(WNDCLASSW)]
user32.RegisterClassW.restype = wintypes.ATOM
user32.CreateWindowExW.argtypes = [wintypes.DWORD, wintypes.LPCWSTR, wintypes.LPCWSTR, wintypes.DWORD, ctypes.c_int, ctypes.c_int,
                                   ctypes.c_int, ctypes.c_int, wintypes.HWND, wintypes.HMENU, wintypes.HINSTANCE, wintypes.LPVOID]
user32.CreateWindowExW.restype = wintypes.HWND
user32.FindWindowW.argtypes = [wintypes.LPCWSTR, wintypes.LPCWSTR]
user32.FindWindowW.restype = wintypes.HWND
user32.GetMessageW.argtypes = [ctypes.POINTER(wintypes.MSG), wintypes.HWND, wintypes.UINT, wintypes.UINT]
user32.PostMessageW.argtypes = [wintypes.HWND, wintypes.UINT, wintypes.WPARAM, wintypes.LPARAM]
kernel32.GetModuleHandleW.restype = wintypes.HMODULE


@WNDPROC
def _wndproc(hwnd, msg, wparam, lparam):
    if msg == WM_DESTROY:
        user32.PostQuitMessage(0)
        return 0
    return user32.DefWindowProcW(hwnd, msg, wparam, lparam)


_registered_classes: set[str] = set()


def engine_window_present() -> bool:
    return bool(user32.FindWindowW(None, GAME_ENGINE_TITLE))


def close_helper_windows() -> None:
    """Close standalone `parallax beacon` helpers (matched by our class, so Lenovo's real window is untouched)."""
    import time

    while hwnd := user32.FindWindowW(HELPER_CLASS_NAME, GAME_ENGINE_TITLE):
        user32.PostMessageW(hwnd, WM_CLOSE, 0, 0)
        time.sleep(0.2)
        if user32.FindWindowW(HELPER_CLASS_NAME, GAME_ENGINE_TITLE) == hwnd:
            break


class EngineBeacon:
    """Context manager that keeps the hidden window alive on its own message-loop thread."""

    def __init__(self, class_name: str = _CLASS_NAME):
        self._class_name = class_name
        self._hwnd = None
        self._ready = threading.Event()
        self._thread: threading.Thread | None = None

    def _run(self) -> None:
        hinst = kernel32.GetModuleHandleW(None)
        if self._class_name not in _registered_classes:
            wc = WNDCLASSW(lpfnWndProc=_wndproc, hInstance=hinst, lpszClassName=self._class_name)
            if not user32.RegisterClassW(ctypes.byref(wc)):
                log.warning("RegisterClassW failed: %s", ctypes.get_last_error())
            _registered_classes.add(self._class_name)
        self._hwnd = user32.CreateWindowExW(0, self._class_name, GAME_ENGINE_TITLE, 0, 0, 0, 0, 0, None, None, hinst, None)
        self._ready.set()
        if not self._hwnd:
            log.error("Could not create Game Engine beacon window: %s", ctypes.get_last_error())
            return
        msg = wintypes.MSG()
        while user32.GetMessageW(ctypes.byref(msg), None, 0, 0) > 0:
            user32.TranslateMessage(ctypes.byref(msg))
            user32.DispatchMessageW(ctypes.byref(msg))

    def start(self) -> "EngineBeacon":
        self._thread = threading.Thread(target=self._run, name="engine-beacon", daemon=True)
        self._thread.start()
        self._ready.wait(5)
        log.info("Game Engine beacon window %s", "up" if self._hwnd else "FAILED")
        return self

    def stop(self) -> None:
        if self._hwnd:
            user32.PostMessageW(self._hwnd, WM_CLOSE, 0, 0)
            if self._thread:
                self._thread.join(3)
            self._hwnd = None

    def __enter__(self) -> "EngineBeacon":
        return self.start()

    def __exit__(self, *exc) -> None:
        self.stop()
