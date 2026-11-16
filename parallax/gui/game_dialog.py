from pathlib import Path

from PySide6.QtWidgets import (
    QComboBox,
    QDialog,
    QDialogButtonBox,
    QFileDialog,
    QFormLayout,
    QHBoxLayout,
    QLabel,
    QLineEdit,
    QPushButton,
    QSpinBox,
    QVBoxLayout,
    QWidget,
)

from .. import lenovo, pe
from ..library import PROXY_CHOICES, Game
from ..scanner.heuristics import resolve_in_dir


def _browse_row(edit: QLineEdit, on_browse) -> QWidget:
    row = QWidget()
    layout = QHBoxLayout(row)
    layout.setContentsMargins(0, 0, 0, 0)
    layout.addWidget(edit, 1)
    button = QPushButton("Browse...")
    button.clicked.connect(on_browse)
    layout.addWidget(button)
    return row


class GameDialog(QDialog):
    def __init__(self, parent=None, game: Game | None = None):
        super().__init__(parent)
        self.setWindowTitle("Edit game" if game else "Add game")
        self.setMinimumWidth(640)
        self._game = game

        self.name = QLineEdit()
        self.game_exe = QLineEdit()
        self.game_exe.setPlaceholderText("The real game .exe; 3D files are copied next to it")
        self.launch = QLineEdit()
        self.launch.setPlaceholderText("Leave empty to start the game .exe, or pick a launcher .exe / steam:// / uplay:// link")
        self.launch_args = QLineEdit()
        self.template = QComboBox()
        for preset in lenovo.list_presets():
            self.template.addItem(lenovo.preset_label(preset), preset)
        self.proxy = QComboBox()
        self.proxy.addItems(PROXY_CHOICES)
        self.start_timeout = QSpinBox(minimum=10, maximum=3600, suffix=" s")
        self.restart_grace = QSpinBox(minimum=0, maximum=600, suffix=" s")
        self.detected = QLabel()
        self.detected.setWordWrap(True)

        form = QFormLayout()
        form.addRow("Name", self.name)
        form.addRow("Game executable", _browse_row(self.game_exe, self._browse_game))
        form.addRow("Launch via", _browse_row(self.launch, self._browse_launch))
        form.addRow("Launch arguments", self.launch_args)
        form.addRow("Starting preset", self.template)
        form.addRow("ReShade proxy DLL", self.proxy)
        form.addRow("Wait for start", self.start_timeout)
        form.addRow("Restart grace", self.restart_grace)
        form.addRow("Detected", self.detected)

        buttons = QDialogButtonBox(QDialogButtonBox.StandardButton.Save | QDialogButtonBox.StandardButton.Cancel)
        buttons.accepted.connect(self._accept)
        buttons.rejected.connect(self.reject)

        layout = QVBoxLayout(self)
        layout.addLayout(form)
        layout.addWidget(buttons)

        self.game_exe.editingFinished.connect(self._refresh_detected)
        self._load(game)

    def _load(self, game: Game | None) -> None:
        g = game or Game(id="", name="", game_exe="")
        self.name.setText(g.name)
        self.game_exe.setText(g.game_exe)
        self.launch.setText(g.launch)
        self.launch_args.setText(g.launch_args)
        self.template.setCurrentIndex(max(0, self.template.findData(g.template)))
        self.proxy.setCurrentText(g.proxy_dll)
        self.start_timeout.setValue(g.start_timeout)
        self.restart_grace.setValue(g.restart_grace)
        self.template.setEnabled(game is None)
        if game is not None:
            self.template.setToolTip("Use 'Reset profile' in the main window to re-seed from another preset.")
        self._refresh_detected()

    def _browse_game(self) -> None:
        path, _ = QFileDialog.getOpenFileName(self, "Choose the game executable", self.game_exe.text(), "Programs (*.exe)")
        if not path:
            return
        exe = Path(path)
        choice = resolve_in_dir(exe.parent, exe)
        if choice and choice.game_exe != exe:
            # Unreal bootstrap picked: inject next to the real Shipping exe, but keep launching what the user chose.
            self.game_exe.setText(str(choice.game_exe))
            if not self.launch.text():
                self.launch.setText(str(exe))
        else:
            self.game_exe.setText(str(exe))
        if not self.name.text():
            self.name.setText(exe.parent.name if exe.parent.name.lower() not in {"win64", "bin", "x64", "binaries"} else exe.stem)
        preset = lenovo.preset_for_exe(self.game_exe.text())
        if preset and self.template.isEnabled():
            self.template.setCurrentIndex(max(0, self.template.findData(preset)))
        self._refresh_detected()

    def _browse_launch(self) -> None:
        path, _ = QFileDialog.getOpenFileName(self, "Choose a launcher executable", self.launch.text(), "Programs (*.exe)")
        if path:
            self.launch.setText(path)

    def _refresh_detected(self) -> None:
        exe = Path(self.game_exe.text())
        if not exe.is_file():
            self.detected.setText("Choose a game executable.")
            self._api, self._anticheat = pe.API_UNKNOWN, []
            return
        info = pe.read_pe(exe)
        self._api = info.graphics_api if info else pe.API_UNKNOWN
        self._anticheat = pe.detect_anticheat(exe.parent, max_depth=2)
        parts = [f"Graphics: {self._api}", "64-bit" if info and info.is_64bit else "NOT 64-bit (unsupported)"]
        if self._api not in pe.SUPPORTED_APIS and self._api != pe.API_UNKNOWN:
            parts.append("This API is not supported by the BOE weaver yet")
        if self._anticheat:
            parts.append("Anti-cheat: " + ", ".join(self._anticheat) + " (may block ReShade)")
        self.detected.setText(" | ".join(parts))

    def _accept(self) -> None:
        if not self.name.text().strip() or not Path(self.game_exe.text()).is_file():
            self.detected.setText("A name and an existing game executable are required.")
            return
        self.accept()

    def result_game(self) -> Game:
        g = self._game or Game(id="", name="", game_exe="", source="manual")
        g.name = self.name.text().strip()
        g.game_exe = str(Path(self.game_exe.text()))
        g.launch = self.launch.text().strip()
        g.launch_args = self.launch_args.text().strip()
        g.template = self.template.currentData()
        g.proxy_dll = self.proxy.currentText()
        g.start_timeout = self.start_timeout.value()
        g.restart_grace = self.restart_grace.value()
        g.graphics_api = self._api
        g.anticheat = self._anticheat
        return g
