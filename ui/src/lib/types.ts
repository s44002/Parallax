export type Mode = "session" | "permanent" | null;

export interface Game {
  id: string;
  name: string;
  gameExe: string;
  launch: string;
  launchArgs: string;
  source: string;
  template: string;
  templateLabel: string;
  proxyDll: string;
  graphicsApi: string;
  anticheat: string[];
  supported: boolean;
  startTimeout: number;
  restartGrace: number;
  depth: number | null;
  popout: number | null;
  exists: boolean;
  art: { cover?: string | null; hero?: string | null; logo?: string | null; header?: string | null };
  mode: Mode;
  running: boolean;
}

export interface Preset {
  id: string;
  label: string;
}

export interface Hotkey {
  action: string;
  keys: string[];
}

export interface Bootstrap {
  version: string;
  lenovoInstalled: boolean;
  boeService: boolean;
  reshadeVersion: string | null;
  hotkeys: Hotkey[];
  presets: Preset[];
  proxyChoices: string[];
  settings: { custom_folders: string[] };
  games: Game[];
}

export interface Inspection {
  ok: boolean;
  error?: string;
  name: string;
  gameExe: string;
  launch: string;
  graphicsApi: string;
  is64: boolean;
  anticheat: string[];
  preset: string;
}

export interface ScanResult {
  index: number;
  name: string;
  source: string;
  gameExe: string;
  launch: string;
  graphicsApi: string;
  anticheat: string[];
  preset: string | null;
  presetLabel: string | null;
  supported: boolean;
  inLibrary: boolean;
}

export interface Result<T = unknown> {
  ok: boolean;
  error?: string;
  game?: Game;
  path?: string;
  data?: T;
}
