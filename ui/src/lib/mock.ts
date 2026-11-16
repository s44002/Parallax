import type { ParallaxApi } from "./api";
import type { Bootstrap, Game, ScanResult } from "./types";

const steam = (id: number, file: string) => `https://cdn.cloudflare.steamstatic.com/steam/apps/${id}/${file}`;
const hashed = (id: number, path: string) => `https://shared.akamai.steamstatic.com/store_item_assets/steam/apps/${id}/${path}`;

const base: Omit<Game, "id" | "name" | "gameExe" | "art"> = {
  launch: "",
  launchArgs: "",
  source: "Custom",
  template: "Default",
  templateLabel: "Default (generic starting point)",
  proxyDll: "dxgi.dll",
  graphicsApi: "DirectX 12",
  anticheat: [],
  supported: true,
  startTimeout: 300,
  restartGrace: 20,
  depth: 50,
  popout: 10,
  exists: true,
  mode: null,
  running: false,
};

let games: Game[] = [
  {
    ...base, id: "death-stranding-2", name: "DEATH STRANDING 2", gameExe: "C:\\Game-lib-ext\\DEATH STRANDING 2\\DS2.exe",
    template: "ds", templateLabel: "Death Stranding", depth: 58.5, popout: 32,
    art: {
      cover: hashed(3280350, "9b523fd411eeaefe80f238489745325a1cd2317f/library_capsule_2x.jpg"),
      hero: hashed(3280350, "972e2623410ee0701001fb07373fef4ea94f7b31/library_hero.jpg"),
    },
  },
  {
    ...base, id: "assassin-s-creed-valhalla", name: "Assassin's Creed Valhalla", source: "Ubisoft", mode: "permanent",
    gameExe: "C:\\Game-lib-ext\\Assassin's Creed Valhalla\\ACValhalla.exe", launch: "uplay://launch/13504/0",
    art: { cover: steam(2208920, "library_600x900_2x.jpg"), hero: steam(2208920, "library_hero.jpg"), logo: steam(2208920, "logo.png") },
  },
  {
    ...base, id: "it-takes-two", name: "It Takes Two", graphicsApi: "DirectX 11", running: true, mode: "session",
    gameExe: "C:\\Game-lib-ext\\It Takes Two\\Nuts\\Binaries\\Win64\\ItTakesTwo.exe",
    art: { cover: steam(1426210, "library_600x900_2x.jpg"), hero: steam(1426210, "library_hero.jpg"), logo: steam(1426210, "logo.png") },
  },
  {
    ...base, id: "train-sim-world-7", name: "Train Sim World 7", graphicsApi: "DirectX 11",
    gameExe: "C:\\Game-lib-ext\\Train Sim World 7\\WindowsNoEditor\\TS2Prototype\\Binaries\\Win64\\TrainSimWorld.exe",
    art: {
      cover: hashed(4678800, "3bc052130aa8c7bab329acf85f165975ce1c1f92/library_capsule_2x.jpg"),
      hero: hashed(4678800, "9a55058ac3856cd3bdb38ef2fdfe5f58ef2184ab/library_hero.jpg"),
    },
  },
  {
    ...base, id: "overcooked-2", name: "Overcooked! 2", source: "GOG", graphicsApi: "DirectX 11/12",
    gameExe: "C:\\Game-lib-ext\\Overcooked! 2\\Overcooked2.exe", art: {},
  },
  {
    ...base, id: "x4", name: "X4: Foundations", source: "Steam", graphicsApi: "Vulkan", supported: false,
    gameExe: "C:\\Program Files (x86)\\Steam\\steamapps\\common\\X4 Foundations\\X4.exe",
    art: { cover: steam(392160, "library_600x900_2x.jpg"), hero: steam(392160, "library_hero.jpg") },
  },
];

const delay = <T,>(v: T, ms = 250) => new Promise<T>((r) => setTimeout(() => r(v), ms));

const scanResults: ScanResult[] = [
  { index: 0, name: "Cyberpunk 2077", source: "Steam", gameExe: "D:\\SteamLibrary\\steamapps\\common\\Cyberpunk 2077\\bin\\x64\\Cyberpunk2077.exe", launch: "steam://rungameid/1091500", graphicsApi: "DirectX 12", anticheat: [], preset: "Cyberpunk2077", presetLabel: "Cyberpunk 2077", supported: true, inLibrary: false },
  { index: 1, name: "Rocket League", source: "Epic", gameExe: "C:\\Program Files\\Epic Games\\rocketleague\\Binaries\\Win64\\RocketLeague.exe", launch: "", graphicsApi: "DirectX 11", anticheat: ["EasyAntiCheat"], preset: null, presetLabel: null, supported: true, inLibrary: false },
  { index: 2, name: "DEATH STRANDING 2", source: "Custom", gameExe: games[0].gameExe, launch: "", graphicsApi: "DirectX 12", anticheat: [], preset: null, presetLabel: null, supported: true, inLibrary: true },
  { index: 3, name: "X4: Foundations", source: "Steam", gameExe: games[5].gameExe, launch: "", graphicsApi: "Vulkan", anticheat: [], preset: null, presetLabel: null, supported: false, inLibrary: true },
];

export const mockApi: ParallaxApi = {
  bootstrap: () =>
    delay<Bootstrap>({
      version: "0.1.0-preview",
      lenovoInstalled: true,
      boeService: true,
      reshadeVersion: "6.8.0",
      hotkeys: [
        { action: "Toggle 3D", keys: ["Ctrl", "O"] },
        { action: "Toggle overlay", keys: ["Ctrl", "L"] },
        { action: "Depth -", keys: ["Ctrl", "K"] },
        { action: "Depth +", keys: ["Ctrl", "I"] },
        { action: "Pop-out -", keys: ["Ctrl", "J"] },
        { action: "Pop-out +", keys: ["Ctrl", "U"] },
      ],
      presets: [
        { id: "Default", label: "Default (generic starting point)" },
        { id: "ds", label: "Death Stranding" },
        { id: "Cyberpunk2077", label: "Cyberpunk 2077" },
        { id: "wukong", label: "Black Myth: Wukong" },
      ],
      proxyChoices: ["dxgi.dll", "d3d11.dll"],
      settings: { custom_folders: ["C:\\Game-lib-ext"] },
      games,
    }, 600),
  get_games: () => delay(games),
  get_status: () => delay(Object.fromEntries(games.map((g) => [g.id, { mode: g.mode, running: g.running }]))),
  play: (id) => { games = games.map((g) => (g.id === id ? { ...g, running: true, mode: g.mode ?? "session" } : g)); return delay({ ok: true }); },
  set_permanent: (id, enabled) => {
    games = games.map((g) => (g.id === id ? { ...g, mode: enabled ? "permanent" : null } : g));
    return delay({ ok: true, game: games.find((g) => g.id === id) }, 700);
  },
  create_shortcut: (id) => delay({ ok: true, path: `C:\\Users\\you\\Desktop\\${id} (3D).lnk` }),
  set_tuning: (id, depth, popout) => { games = games.map((g) => (g.id === id ? { ...g, depth, popout } : g)); return delay({ ok: true }, 80); },
  reset_profile: (id, preset) => { games = games.map((g) => (g.id === id ? { ...g, template: preset, templateLabel: preset, depth: 50, popout: 10 } : g)); return delay({ ok: true, game: games.find((g) => g.id === id) }); },
  update_game: (id, fields) => { games = games.map((g) => (g.id === id ? { ...g, ...fields } : g)); return delay({ ok: true, game: games.find((g) => g.id === id) }); },
  remove_game: (id) => { games = games.filter((g) => g.id !== id); return delay({ ok: true }); },
  open_folder: () => delay(undefined),
  open_logs: () => delay(undefined),
  inspect_exe: (path) => delay({ ok: true, name: "My Game", gameExe: path, launch: "", graphicsApi: "DirectX 12", is64: true, anticheat: [], preset: "Default" }),
  add_game: (data) => {
    const game: Game = { ...base, id: `game-${Date.now()}`, name: data.name ?? "Game", gameExe: data.gameExe ?? "", art: {} };
    games = [...games, game];
    return delay({ ok: true, game });
  },
  pick_exe: () => delay("C:\\Games\\My Game\\Game.exe"),
  pick_folder: () => delay("D:\\Games"),
  scan: async () => {
    for (const msg of ["Scanning Steam...", "Scanning Epic...", "Scanning GOG...", "Scanning Xbox...", "Scanning custom folders...", "Inspecting Cyberpunk 2077..."]) {
      window.dispatchEvent(new CustomEvent("parallax", { detail: { event: "scan-progress", payload: msg } }));
      await delay(null, 380);
    }
    return scanResults;
  },
  add_scanned: (indexes) => {
    const added = indexes.map((i) => ({ ...base, id: `scan-${i}`, name: scanResults[i].name, gameExe: scanResults[i].gameExe, source: scanResults[i].source, art: {} }));
    games = [...games, ...added];
    return delay(added);
  },
  save_settings: () => delay(undefined),
  window_minimize: () => delay(undefined),
  window_toggle_maximize: () => delay(undefined),
  window_close: () => delay(undefined),
};
