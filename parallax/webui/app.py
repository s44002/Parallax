import ctypes
import os
from pathlib import Path

import webview

from .. import APP_NAME, art, paths, system
from ..beacon import EngineBeacon
from .api import Api

DIST = Path(__file__).parent / "dist" / "index.html"
ICON = Path(__file__).parent / "assets" / "parallax.ico"
APP_USER_MODEL_ID = "Parallax.GlassesFree3D"


def run() -> int:
    paths.ensure_data_dirs()
    # Without its own AppUserModelID, Windows groups the window under pythonw.exe and shows the Python icon.
    ctypes.windll.shell32.SetCurrentProcessExplicitAppUserModelID(APP_USER_MODEL_ID)
    art.start_server()
    api = Api()
    url = os.environ.get("PARALLAX_DEV_URL") or str(DIST)
    if not os.environ.get("PARALLAX_DEV_URL") and not DIST.exists():
        system.message_box("The Parallax interface has not been built yet.\nRun: npm run build  (inside the ui folder)", error=True)
        return 1
    window = webview.create_window(
        APP_NAME,
        url=url,
        js_api=api,
        width=1320,
        height=840,
        min_size=(1040, 680),
        frameless=True,
        easy_drag=False,
        background_color="#07070b",
    )
    api._attach(window)
    window.events.shown += lambda: api.log_timing("native window shown")
    window.events.loaded += lambda: api.log_timing("page loaded")
    api.log_timing("starting webview")
    beacon = EngineBeacon().start()
    webview.start(http_server=True, private_mode=False, storage_path=str(paths.DATA_DIR / "webview"), icon=str(ICON))
    beacon.stop()
    return 0
