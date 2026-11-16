import type { Bootstrap, Game, Inspection, Result, ScanResult } from "./types";
import { mockApi } from "./mock";

export interface ParallaxApi {
  bootstrap(): Promise<Bootstrap>;
  get_games(): Promise<Game[]>;
  get_status(): Promise<Record<string, { mode: Game["mode"]; running: boolean }>>;
  play(id: string): Promise<Result>;
  set_permanent(id: string, enabled: boolean): Promise<Result>;
  create_shortcut(id: string): Promise<Result>;
  set_tuning(id: string, depth: number, popout: number): Promise<Result>;
  reset_profile(id: string, preset: string): Promise<Result>;
  update_game(id: string, fields: Partial<Game>): Promise<Result>;
  remove_game(id: string): Promise<Result>;
  open_folder(id: string, which: "profile" | "game"): Promise<void>;
  open_logs(): Promise<void>;
  inspect_exe(path: string): Promise<Inspection>;
  add_game(data: Partial<Inspection> & { preset?: string; launchArgs?: string }): Promise<Result>;
  pick_exe(): Promise<string | null>;
  pick_folder(): Promise<string | null>;
  scan(folders: string[]): Promise<ScanResult[]>;
  add_scanned(indexes: number[]): Promise<Game[]>;
  save_settings(settings: Record<string, unknown>): Promise<void>;
  window_minimize(): Promise<void>;
  window_toggle_maximize(): Promise<void>;
  window_close(): Promise<void>;
}

declare global {
  interface Window {
    pywebview?: { api: Partial<ParallaxApi> & { log_timing?: (stage: string) => Promise<void> } };
    chrome?: { webview?: unknown };
  }
}

/** True inside the desktop app's WebView2, even before pywebview has injected its bridge. */
export const isDesktop = () => typeof window !== "undefined" && (!!window.chrome?.webview || !!window.pywebview);

const bridgeReady = () => typeof window.pywebview?.api?.bootstrap === "function";

/**
 * Resolves once pywebview's bridge is fully populated. pywebview creates `window.pywebview.api`
 * before it attaches the methods, so the object alone is not enough. A plain browser gets the mock.
 */
export function getApi(): Promise<ParallaxApi> {
  return new Promise((resolve) => {
    const done = () => {
      clearInterval(poll);
      window.removeEventListener("pywebviewready", check);
      resolve(window.pywebview!.api as ParallaxApi);
    };
    const check = () => bridgeReady() && done();
    const poll = setInterval(check, 50);
    window.addEventListener("pywebviewready", check);
    if (!isDesktop()) {
      setTimeout(() => {
        if (bridgeReady()) return;
        clearInterval(poll);
        window.removeEventListener("pywebviewready", check);
        resolve(mockApi);
      }, 1200);
    }
    check();
  });
}

export type ParallaxEvent =
  | { event: "scan-progress"; payload: string }
  | { event: "game-updated"; payload: Game };

export function onParallaxEvent(handler: (e: ParallaxEvent) => void) {
  const listener = (e: Event) => handler((e as CustomEvent<ParallaxEvent>).detail);
  window.addEventListener("parallax", listener);
  return () => window.removeEventListener("parallax", listener);
}
