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
    pywebview?: { api: ParallaxApi };
  }
}

export const isDesktop = () => typeof window !== "undefined" && !!window.pywebview;

/** Resolves once pywebview has injected its bridge; falls back to a mock in a plain browser. */
export function getApi(): Promise<ParallaxApi> {
  return new Promise((resolve) => {
    if (window.pywebview?.api) return resolve(window.pywebview.api);
    const timer = setTimeout(() => resolve(mockApi), 1200);
    window.addEventListener(
      "pywebviewready",
      () => {
        clearTimeout(timer);
        resolve(window.pywebview!.api);
      },
      { once: true },
    );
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
