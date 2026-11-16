import argparse
import logging
import sys

from . import APP_NAME, actions, injector, lenovo, system
from .library import Library

log = logging.getLogger("parallax")


def _game_or_exit(library: Library, game_id: str):
    game = library.games.get(game_id)
    if game is None:
        system.message_box(f"No game with id '{game_id}' in the Parallax library.", error=True)
        sys.exit(2)
    return game


def main() -> None:
    system.setup_logging()
    parser = argparse.ArgumentParser(prog="parallax", description=f"{APP_NAME}: glasses-free 3D for any DX11/12 game")
    sub = parser.add_subparsers(dest="command")
    for name in ("play", "install", "remove"):
        sub.add_parser(name).add_argument("game_id")
    sub.add_parser("list")
    sub.add_parser("beacon", help="keep the Game Engine beacon window alive (for Always-3D games)")
    args = parser.parse_args()

    if args.command == "beacon":
        from .beacon import HELPER_CLASS_NAME, EngineBeacon, user32

        if user32.FindWindowW(HELPER_CLASS_NAME, None):
            log.info("Beacon helper already running")
            return
        beacon = EngineBeacon(HELPER_CLASS_NAME).start()
        beacon._thread.join()
        return

    if args.command is None:
        from .webui.app import run

        sys.exit(run())

    library = Library()
    if args.command == "list":
        for g in library.games.values():
            print(f"{g.id:30} {g.name:35} {injector.installed_mode(g) or '-':10} {g.game_exe}")
        return

    if not lenovo.is_installed():
        system.message_box("Lenovo 3D Studio is not installed; Parallax needs its 3D runtime files.", error=True)
        sys.exit(3)

    game = _game_or_exit(library, args.game_id)
    try:
        if args.command == "play":
            actions.play(game, status=lambda m: log.info("[%s] %s", game.id, m))
        elif args.command == "install":
            actions.install_permanent(game)
        elif args.command == "remove":
            actions.remove_files(game)
    except Exception as exc:
        log.exception("%s failed for %s", args.command, game.id)
        system.message_box(f"{args.command.title()} failed for {game.name}:\n\n{exc}", error=True)
        sys.exit(1)


if __name__ == "__main__":
    main()
