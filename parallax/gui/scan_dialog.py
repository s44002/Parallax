from PySide6.QtCore import QObject, Qt, QThread, Signal
from PySide6.QtWidgets import (
    QAbstractItemView,
    QDialog,
    QDialogButtonBox,
    QFileDialog,
    QHBoxLayout,
    QHeaderView,
    QLabel,
    QListWidget,
    QPushButton,
    QTableWidget,
    QTableWidgetItem,
    QVBoxLayout,
)

from .. import lenovo, system
from ..library import Library
from ..scanner import Candidate, scan_all

COLUMNS = ("Game", "Source", "Graphics", "Lenovo preset", "Anti-cheat", "Game executable")


class _ScanWorker(QObject):
    progress = Signal(str)
    finished = Signal(list)

    def __init__(self, folders: list[str]):
        super().__init__()
        self.folders = folders

    def run(self) -> None:
        self.finished.emit(scan_all(self.folders, self.progress.emit))


class ScanDialog(QDialog):
    def __init__(self, library: Library, parent=None):
        super().__init__(parent)
        self.setWindowTitle("Scan for games")
        self.resize(1100, 600)
        self.library = library
        self.settings = system.load_settings()
        self.candidates: list[Candidate] = []

        self.folders = QListWidget()
        self.folders.addItems(self.settings.get("custom_folders", []))
        self.folders.setMaximumHeight(90)
        add_folder = QPushButton("Add folder...")
        add_folder.clicked.connect(self._add_folder)
        remove_folder = QPushButton("Remove folder")
        remove_folder.clicked.connect(lambda: [self.folders.takeItem(self.folders.row(i)) for i in self.folders.selectedItems()])
        self.scan_button = QPushButton("Scan")
        self.scan_button.clicked.connect(self._scan)

        folder_buttons = QVBoxLayout()
        for b in (add_folder, remove_folder, self.scan_button):
            folder_buttons.addWidget(b)
        folder_row = QHBoxLayout()
        folder_row.addWidget(self.folders, 1)
        folder_row.addLayout(folder_buttons)

        self.status = QLabel("Steam, Epic, GOG, Xbox and Ubisoft are scanned automatically. Add any other game folders above.")
        self.table = QTableWidget(0, len(COLUMNS))
        self.table.setHorizontalHeaderLabels(COLUMNS)
        self.table.setSelectionBehavior(QAbstractItemView.SelectionBehavior.SelectRows)
        self.table.horizontalHeader().setSectionResizeMode(QHeaderView.ResizeMode.ResizeToContents)
        self.table.horizontalHeader().setStretchLastSection(True)
        self.table.verticalHeader().setVisible(False)

        buttons = QDialogButtonBox()
        self.add_button = buttons.addButton("Add checked games", QDialogButtonBox.ButtonRole.AcceptRole)
        buttons.addButton(QDialogButtonBox.StandardButton.Close)
        buttons.accepted.connect(self.accept)
        buttons.rejected.connect(self.reject)

        layout = QVBoxLayout(self)
        layout.addWidget(QLabel("Custom game folders (each subfolder is treated as one game):"))
        layout.addLayout(folder_row)
        layout.addWidget(self.status)
        layout.addWidget(self.table, 1)
        layout.addWidget(buttons)

    def _add_folder(self) -> None:
        folder = QFileDialog.getExistingDirectory(self, "Choose a folder that contains game folders")
        if folder:
            self.folders.addItem(folder)

    def _folder_list(self) -> list[str]:
        return [self.folders.item(i).text() for i in range(self.folders.count())]

    def _scan(self) -> None:
        self.settings["custom_folders"] = self._folder_list()
        system.save_settings(self.settings)
        self.scan_button.setEnabled(False)
        self.table.setRowCount(0)
        self._thread = QThread(self)
        self._worker = _ScanWorker(self._folder_list())
        self._worker.moveToThread(self._thread)
        self._thread.started.connect(self._worker.run)
        self._worker.progress.connect(self.status.setText)
        self._worker.finished.connect(self._show_results)
        self._worker.finished.connect(self._thread.quit)
        self._thread.start()

    def _show_results(self, candidates: list[Candidate]) -> None:
        self.candidates = candidates
        self.scan_button.setEnabled(True)
        self.table.setRowCount(len(candidates))
        for row, c in enumerate(candidates):
            already = self.library.find_by_exe(str(c.game_exe)) is not None
            values = (
                c.name,
                c.source,
                c.graphics_api,
                lenovo.preset_label(c.preset) if c.preset else "-",
                ", ".join(c.anticheat) or "-",
                str(c.game_exe),
            )
            for col, value in enumerate(values):
                item = QTableWidgetItem(value)
                item.setFlags(item.flags() & ~Qt.ItemFlag.ItemIsEditable)
                self.table.setItem(row, col, item)
            check = self.table.item(row, 0)
            if already:
                check.setText(f"{c.name} (in library)")
                check.setFlags(check.flags() & ~Qt.ItemFlag.ItemIsUserCheckable & ~Qt.ItemFlag.ItemIsEnabled)
            else:
                check.setFlags(check.flags() | Qt.ItemFlag.ItemIsUserCheckable)
                default_on = c.graphics_api in ("DirectX 12", "DirectX 11", "DirectX 11/12")
                check.setCheckState(Qt.CheckState.Checked if default_on else Qt.CheckState.Unchecked)
        self.status.setText(f"Found {len(candidates)} games. Unsupported or unknown graphics APIs are left unchecked.")

    def checked_candidates(self) -> list[Candidate]:
        result = []
        for row, c in enumerate(self.candidates):
            item = self.table.item(row, 0)
            if item and item.flags() & Qt.ItemFlag.ItemIsUserCheckable and item.checkState() == Qt.CheckState.Checked:
                result.append(c)
        return result
