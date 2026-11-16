"""Builds the main window and scan dialog offscreen, and creates a shortcut in a temp folder."""
import os
import shutil
import tempfile
from pathlib import Path

os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")

from PySide6.QtWidgets import QApplication  # noqa: E402

from parallax import paths, system  # noqa: E402
from parallax.library import Game, Library  # noqa: E402
from parallax.scanner import scan_all  # noqa: E402


def test_gui():
    tmp = Path(tempfile.mkdtemp(prefix="parallax-gui-"))
    try:
        paths.LIBRARY_FILE = tmp / "library.json"
        paths.PROFILES_DIR = tmp / "profiles"
        paths.SETTINGS_FILE = tmp / "settings.json"

        from parallax.gui import main_window, scan_dialog

        main_window.Library = lambda: Library(file=paths.LIBRARY_FILE)
        app = QApplication.instance() or QApplication([])
        win = main_window.MainWindow()
        win.library.add(Game(id="", name="Death Stranding 2", game_exe=r"C:\Game-lib-ext\DEATH STRANDING 2\DS2.exe",
                             template="ds", graphics_api="DirectX 12"))
        win._reload_list()
        assert win.title.text() == "Death Stranding 2"
        print("details:", {k: v.text() for k, v in win.fields.items()})

        dlg = scan_dialog.ScanDialog(win.library, win)
        dlg._show_results(scan_all([r"C:\Game-lib-ext"]))
        print("checked by default:", [c.name for c in dlg.checked_candidates()])

        lnk = tmp / "Test (3D).lnk"
        system.create_shortcut(lnk, system.python_gui_exe(), "-m parallax play test", str(tmp), r"C:\Windows\System32\PING.EXE,0", "test")
        assert lnk.exists()
        print("desktop dir:", system.desktop_dir())
        win.close()
        print("GUI smoke OK")
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


if __name__ == "__main__":
    test_gui()
