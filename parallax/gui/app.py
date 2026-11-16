import sys

from PySide6.QtWidgets import QApplication

from .. import APP_NAME, paths
from .main_window import MainWindow


def run() -> int:
    paths.ensure_data_dirs()
    app = QApplication(sys.argv)
    app.setApplicationName(APP_NAME)
    app.setStyle("Fusion")
    window = MainWindow()
    window.show()
    return app.exec()
