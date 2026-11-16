import { createContext, useCallback, useContext, useEffect, useMemo, useRef, useState, type ReactNode } from "react";
import { toast } from "sonner";
import { getApi, onParallaxEvent, type ParallaxApi } from "./api";
import type { Bootstrap, Game } from "./types";

export type BootStage = "bridge" | "library" | "ready";

export type View = { name: "library" } | { name: "game"; id: string } | { name: "discover" } | { name: "settings" };

interface Store {
  api: ParallaxApi | null;
  boot: Bootstrap | null;
  bootStage: BootStage;
  bootError: string | null;
  retryBoot: () => void;
  games: Game[];
  view: View;
  navigate: (v: View) => void;
  upsertGame: (g: Game) => void;
  removeGameLocal: (id: string) => void;
  refreshGames: () => Promise<void>;
  play: (g: Game) => Promise<void>;
  addOpen: boolean;
  setAddOpen: (v: boolean) => void;
}

const Ctx = createContext<Store | null>(null);

export function StoreProvider({ children }: { children: ReactNode }) {
  const [api, setApi] = useState<ParallaxApi | null>(null);
  const [boot, setBoot] = useState<Bootstrap | null>(null);
  const [games, setGames] = useState<Game[]>([]);
  const [view, setView] = useState<View>({ name: "library" });
  const [addOpen, setAddOpen] = useState(false);
  const apiRef = useRef<ParallaxApi | null>(null);

  const [bootStage, setBootStage] = useState<BootStage>("bridge");
  const [bootError, setBootError] = useState<string | null>(null);
  const [bootAttempt, setBootAttempt] = useState(0);
  const retryBoot = useCallback(() => {
    setBootError(null);
    setBootAttempt((n) => n + 1);
  }, []);

  useEffect(() => {
    let cancelled = false;
    (async () => {
      try {
        setBootStage("bridge");
        const a = await getApi();
        if (cancelled) return;
        window.pywebview?.api?.log_timing?.("bridge connected").catch(() => {});
        apiRef.current = a;
        setApi(a);
        setBootStage("library");
        const b = await a.bootstrap();
        if (cancelled) return;
        setBootStage("ready");
        setGames(b.games);
        setBoot(b);
      } catch (e) {
        if (!cancelled) setBootError(e instanceof Error ? e.message : String(e));
      }
    })();
    return () => {
      cancelled = true;
    };
  }, [bootAttempt]);

  useEffect(
    () =>
      onParallaxEvent((e) => {
        if (e.event === "game-updated") setGames((gs) => gs.map((g) => (g.id === e.payload.id ? e.payload : g)));
      }),
    [],
  );

  // Live status: running / installed, without re-reading every profile.
  const seenRunning = useRef(new Set<string>());
  useEffect(() => {
    if (!api) return;
    const tick = async () => {
      const status = await api.get_status();
      setGames((gs) => {
        let changed = false;
        const next = gs.map((g) => {
          const s = status[g.id];
          if (!s) return g;
          if (s.running) seenRunning.current.add(g.id);
          // A session is over only once its files are gone, and only worth announcing if the game actually ran.
          if (g.mode === "session" && s.mode === null && seenRunning.current.delete(g.id)) {
            toast(`${g.name} closed`, { description: "3D settings saved to its profile." });
          }
          if (s.running !== g.running || s.mode !== g.mode) {
            changed = true;
            return { ...g, ...s };
          }
          return g;
        });
        return changed ? next : gs;
      });
    };
    const id = setInterval(tick, 1500);
    return () => clearInterval(id);
  }, [api]);

  const upsertGame = useCallback((g: Game) => {
    setGames((gs) => {
      const exists = gs.some((x) => x.id === g.id);
      const next = exists ? gs.map((x) => (x.id === g.id ? g : x)) : [...gs, g];
      return next.sort((a, b) => a.name.localeCompare(b.name));
    });
  }, []);

  const removeGameLocal = useCallback((id: string) => setGames((gs) => gs.filter((g) => g.id !== id)), []);

  const refreshGames = useCallback(async () => {
    if (apiRef.current) setGames(await apiRef.current.get_games());
  }, []);

  const play = useCallback(async (g: Game) => {
    if (!apiRef.current) return;
    const r = await apiRef.current.play(g.id);
    if (r.ok) {
      toast.success(`Launching ${g.name} in 3D`, { description: "3D files are copied in, then removed when you quit." });
      setGames((gs) => gs.map((x) => (x.id === g.id && x.mode === null ? { ...x, mode: "session" } : x)));
    } else toast.error(r.error ?? "Could not start the game");
  }, []);

  const value = useMemo<Store>(
    () => ({
      api,
      boot,
      bootStage,
      bootError,
      retryBoot,
      games,
      view,
      navigate: setView,
      upsertGame,
      removeGameLocal,
      refreshGames,
      play,
      addOpen,
      setAddOpen,
    }),
    [api, boot, bootStage, bootError, retryBoot, games, view, upsertGame, removeGameLocal, refreshGames, play, addOpen],
  );
  return <Ctx.Provider value={value}>{children}</Ctx.Provider>;
}

export function useStore() {
  const ctx = useContext(Ctx);
  if (!ctx) throw new Error("useStore outside provider");
  return ctx;
}
