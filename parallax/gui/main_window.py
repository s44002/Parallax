import os
import subprocess
from pathlib import Path

from PySide6.QtCore import QFileInfo, QSize, Qt, QTimer
from PySide6.QtGui import QAction, QFont
from PySide6.QtWidgets import (
    QFileIconProvider,
    QFormLayout,
    QGroupBox,
    QHBoxLayout,
    QInputDialog,
    QLabel,
    QListWidget,
    QListWidgetItem,
    QMainWindow,
    QMessageBox,
    QPushButton,
    QSplitter,
    QToolBar,
    QVBoxLayout,
    QWidget,
)

from .. import APP_NAME, actions, injector, lenovo, paths, pe, runner, system
from ..library import MODE_PERMANENT, Game, Library, create_profile, read_depth_popout
from .game_dialog import GameDialog
from .scan_dialog import ScanDialog


class MainWindow(QMainWindow):
    def __init__(self):
        super().__init__()
        self.setWindowTitle(f"{APP_NAME} - glasses-free 3D for any game")
        self.resize(1100, 680)
        self.library = Library()
        self.icons = QFileIconProvider()

        self._build_toolbar()
        self.list = QListWidget()
        self.list.setIconSize(QSize(32, 32))
        self.list.currentItemChanged.connect(lambda *_: self._show_details())

        splitter = QSplitter()
        splitter.addWidget(self.list)
        splitter.addWidget(self._build_details())
        splitter.setSizes([320, 780])
        self.setCentralWidget(splitter)

        self.timer = QTimer(self, interval=2000)
        self.timer.timeout.connect(self._refresh_status)
        self.timer.start()
        self._reload_list()
        if not lenovo.is_installed():
            QMessageBox.critical(self, APP_NAME, "Lenovo 3D Studio was not found. Parallax uses its ReShade and BOE runtime files.")

    # ---------- layout ----------
    def _build_toolbar(self) -> None:
        bar = QToolBar()
        bar.setMovable(False)
        self.addToolBar(bar)
        for text, slot in (("Add game", self._add_game), ("Scan for games", self._scan), ("Open log folder", lambda: os.startfile(paths.LOG_DIR))):
            action = QAction(text, self)
            action.triggered.connect(slot)
            bar.addAction(action)

    def _build_details(self) -> QWidget:
        panel = QWidget()
        layout = QVBoxLayout(panel)

        self.title = QLabel("Add or scan for a game to get started")
        font = QFont()
        font.setPointSize(16)
        font.setBold(True)
        self.title.setFont(font)
        self.warning = QLabel()
        self.warning.setWordWrap(True)
        self.warning.setStyleSheet("color: #d9822b;")

        self.fields = {k: QLabel() for k in ("status", "graphics", "game_exe", "launch", "preset", "depth", "source")}
        for label in self.fields.values():
            label.setTextInteractionFlags(Qt.TextInteractionFlag.TextSelectableByMouse)
            label.setWordWrap(True)
        form = QFormLayout()
        for key, caption in (("status", "Status"), ("graphics", "Graphics"), ("game_exe", "Game executable"), ("launch", "Launch via"),
                             ("preset", "Started from"), ("depth", "Depth / pop-out"), ("source", "Found in")):
            form.addRow(caption, self.fields[key])

        self.play_btn = QPushButton("Play in 3D")
        self.play_btn.setMinimumHeight(44)
        self.play_btn.setStyleSheet("font-size: 15px; font-weight: bold;")
        self.play_btn.clicked.connect(self._play)
        self.install_btn = QPushButton()
        self.install_btn.clicked.connect(self._toggle_install)
        self.shortcut_btn = QPushButton("Create desktop shortcut")
        self.shortcut_btn.clicked.connect(self._shortcut)

        row1 = QHBoxLayout()
        row1.addWidget(self.play_btn, 2)
        row1.addWidget(self.install_btn, 1)
        row1.addWidget(self.shortcut_btn, 1)

        row2 = QHBoxLayout()
        for text, slot in (("Edit...", self._edit), ("Reset profile...", self._reset_profile), ("Open profile folder", self._open_profile),
                           ("Open game folder", self._open_game_dir), ("Remove from library", self._remove_game)):
            b = QPushButton(text)
            b.clicked.connect(slot)
            row2.addWidget(b)

        hotkeys = QGroupBox("In-game controls (from Lenovo Game Engine settings)")
        hk = QFormLayout(hotkeys)
        hk.addRow("ReShade overlay (all parameters)", QLabel("Home"))
        for action, combo in lenovo.read_hotkeys():
            hk.addRow(action, QLabel(combo))
        tip = QLabel("Depth and pop-out changes made in game are saved to this game's profile when the game closes.")
        tip.setWordWrap(True)
        hk.addRow(tip)

        self.action_widgets = [self.play_btn, self.install_btn, self.shortcut_btn, *(row2.itemAt(i).widget() for i in range(row2.count()))]
        layout.addWidget(self.title)
        layout.addWidget(self.warning)
        layout.addLayout(form)
        layout.addLayout(row1)
        layout.addLayout(row2)
        layout.addWidget(hotkeys)
        layout.addStretch(1)
        return panel

    # ---------- list ----------
    def _reload_list(self, select_id: str | None = None) -> None:
        current = select_id or (self._current().id if self._current() else None)
        self.list.clear()
        for game in sorted(self.library.games.values(), key=lambda g: g.name.lower()):
            item = QListWidgetItem(self.icons.icon(QFileInfo(game.game_exe)), game.name)
            item.setData(Qt.ItemDataRole.UserRole, game.id)
            self.list.addItem(item)
            if game.id == current:
                self.list.setCurrentItem(item)
        if self.list.currentItem() is None and self.list.count():
            self.list.setCurrentRow(0)
        self._show_details()

    def _current(self) -> Game | None:
        item = self.list.currentItem()
        return self.library.games.get(item.data(Qt.ItemDataRole.UserRole)) if item else None

    # ---------- details ----------
    def _show_details(self) -> None:
        game = self._current()
        for w in self.action_widgets:
            w.setEnabled(game is not None)
        if game is None:
            self.title.setText("Add or scan for a game to get started")
            self.warning.clear()
            for label in self.fields.values():
                label.clear()
            return
        self.title.setText(game.name)
        warnings = []
        if game.graphics_api not in pe.SUPPORTED_APIS and game.graphics_api != pe.API_UNKNOWN:
            warnings.append(f"{game.graphics_api} is not supported by the BOE weaver yet; 3D will likely not appear.")
        if game.anticheat:
            warnings.append(f"Anti-cheat detected ({', '.join(game.anticheat)}). It may block ReShade or flag online play.")
        if not Path(game.game_exe).exists():
            warnings.append("The game executable no longer exists at this path.")
        self.warning.setText("\n".join(warnings))
        self.warning.setVisible(bool(warnings))
        self.fields["graphics"].setText(game.graphics_api)
        self.fields["game_exe"].setText(game.game_exe)
        self.fields["launch"].setText(game.launch or "(the game executable)")
        self.fields["preset"].setText(lenovo.preset_label(game.template))
        depth, popout = read_depth_popout(game)
        self.fields["depth"].setText(f"{depth:.1f} / {popout:.1f}" if depth is not None and popout is not None else "-")
        self.fields["source"].setText(game.source)
        self._refresh_status()

    def _refresh_status(self) -> None:
        game = self._current()
        if game is None:
            return
        mode = injector.installed_mode(game)
        running = runner.is_running(game)
        if running and mode:
            text = "Running in 3D"
        elif running:
            text = "Running without 3D files (close it, then press Play in 3D)"
        elif mode == MODE_PERMANENT:
            text = "3D files installed permanently; launching from Steam or any shortcut gives 3D"
        elif mode:
            text = "Session files present (a session is starting, or a previous one was interrupted)"
        else:
            text = "Ready; 3D files are copied in only while you play"
        self.fields["status"].setText(text)
        self.install_btn.setText("Remove 3D files" if mode else "Keep 3D files installed")
        self.play_btn.setEnabled(not running)

    # ---------- actions ----------
    def _add_game(self) -> None:
        dialog = GameDialog(self)
        if dialog.exec():
            game = self.library.add(dialog.result_game())
            self._reload_list(game.id)

    def _scan(self) -> None:
        dialog = ScanDialog(self.library, self)
        if not dialog.exec():
            return
        last = None
        for c in dialog.checked_candidates():
            game = Game(
                id="", name=c.name, game_exe=str(c.game_exe), launch=c.launch, source=c.source,
                template=c.preset or "Default", graphics_api=c.graphics_api, anticheat=c.anticheat,
                restart_grace=45 if c.source == "Ubisoft" else 20,
            )
            last = self.library.add(game)
        if last:
            self._reload_list(last.id)

    def _confirm_risks(self, game: Game) -> bool:
        if not self.warning.text():
            return True
        reply = QMessageBox.warning(self, APP_NAME, self.warning.text() + "\n\nContinue anyway?",
                                    QMessageBox.StandardButton.Yes | QMessageBox.StandardButton.No)
        return reply == QMessageBox.StandardButton.Yes

    def _play(self) -> None:
        game = self._current()
        if not game or not self._confirm_risks(game):
            return
        flags = subprocess.DETACHED_PROCESS | subprocess.CREATE_NEW_PROCESS_GROUP
        subprocess.Popen([system.python_gui_exe(), "-m", "parallax", "play", game.id], creationflags=flags, close_fds=True)
        self.fields["status"].setText("Starting 3D session...")

    def _toggle_install(self) -> None:
        game = self._current()
        if not game:
            return
        try:
            if injector.installed_mode(game):
                if runner.is_running(game):
                    QMessageBox.information(self, APP_NAME, "Close the game before removing its 3D files.")
                    return
                actions.remove_files(game)
            else:
                if not self._confirm_risks(game):
                    return
                actions.install_permanent(game)
        except Exception as exc:
            QMessageBox.critical(self, APP_NAME, str(exc))
        self._refresh_status()

    def _shortcut(self) -> None:
        game = self._current()
        if not game:
            return
        try:
            lnk = actions.create_desktop_shortcut(game)
            QMessageBox.information(self, APP_NAME, f"Created {lnk.name} on your desktop.\n\nIt copies the 3D files in, starts the game, "
                                    "and removes the files again when the game closes.")
        except Exception as exc:
            QMessageBox.critical(self, APP_NAME, f"Could not create the shortcut:\n{exc}")

    def _edit(self) -> None:
        game = self._current()
        if not game:
            return
        if injector.installed_mode(game):
            QMessageBox.information(self, APP_NAME, "Remove the installed 3D files before editing this game.")
            return
        dialog = GameDialog(self, game)
        if dialog.exec():
            self.library.update(dialog.result_game())
            self._reload_list(game.id)

    def _reset_profile(self) -> None:
        game = self._current()
        if not game:
            return
        if injector.installed_mode(game):
            QMessageBox.information(self, APP_NAME, "Remove the installed 3D files before resetting the profile.")
            return
        presets = lenovo.list_presets()
        labels = [lenovo.preset_label(p) for p in presets]
        current = presets.index(game.template) if game.template in presets else 0
        label, ok = QInputDialog.getItem(self, "Reset profile", "Re-seed depth settings from this Lenovo preset:\n"
                                         "(your current tweaks for this game will be replaced)", labels, current, False)
        if not ok:
            return
        game.template = presets[labels.index(label)]
        create_profile(game, overwrite=True)
        self.library.update(game)
        self._show_details()

    def _open_profile(self) -> None:
        game = self._current()
        if game:
            game.profile_dir.mkdir(parents=True, exist_ok=True)
            os.startfile(game.profile_dir)

    def _open_game_dir(self) -> None:
        game = self._current()
        if game and game.game_dir.exists():
            os.startfile(game.game_dir)

    def _remove_game(self) -> None:
        game = self._current()
        if not game:
            return
        reply = QMessageBox.question(self, APP_NAME, f"Remove {game.name} from Parallax? Its 3D profile is deleted too; the game itself is untouched.")
        if reply != QMessageBox.StandardButton.Yes:
            return
        try:
            if injector.installed_mode(game):
                actions.remove_files(game)
        except Exception as exc:
            QMessageBox.critical(self, APP_NAME, f"Could not remove the 3D files first:\n{exc}")
            return
        shortcut = actions.shortcut_path(game)
        if shortcut.exists():
            shortcut.unlink()
        self.library.remove(game.id)
        self._reload_list()
