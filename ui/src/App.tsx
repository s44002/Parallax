import { AnimatePresence, motion } from "motion/react";
import { useCallback, useState } from "react";
import { Toaster } from "sonner";
import { Aurora } from "./components/Aurora";
import { Sidebar } from "./components/Sidebar";
import { Splash } from "./components/Splash";
import { TitleBar } from "./components/TitleBar";
import { StoreProvider, useStore } from "./lib/store";
import { AddGameModal } from "./views/AddGameModal";
import { DiscoverView } from "./views/DiscoverView";
import { GameView } from "./views/GameView";
import { LibraryView } from "./views/LibraryView";
import { SettingsView } from "./views/SettingsView";

function Shell() {
  const { view, games } = useStore();
  const [splashDone, setSplashDone] = useState(false);
  const finishSplash = useCallback(() => setSplashDone(true), []);
  const current = view.name === "game" ? games.find((g) => g.id === view.id) : undefined;
  const key = view.name === "game" ? `game-${view.id}` : view.name;

  return (
    <div className="relative flex h-full flex-col">
      <Aurora image={current?.art.hero ?? current?.art.cover} />
      <AnimatePresence>{!splashDone && <Splash onDone={finishSplash} />}</AnimatePresence>
      <div className="relative flex min-h-0 flex-1">
        <Sidebar />
        <div className="relative flex min-w-0 flex-1 flex-col">
          <div className="absolute inset-x-0 top-0 z-40">
            <TitleBar />
          </div>
          <main className="scroll-area relative min-h-0 flex-1 overflow-x-hidden">
            <AnimatePresence mode="wait">
              <motion.div
                key={key}
                initial={{ opacity: 0, y: 14 }}
                animate={{ opacity: 1, y: 0 }}
                exit={{ opacity: 0, y: -10 }}
                transition={{ duration: 0.35, ease: [0.16, 1, 0.3, 1] }}
                className={view.name === "game" ? "" : "h-full pt-14"}
              >
                {view.name === "library" && <LibraryView />}
                {view.name === "game" && <GameView id={view.id} />}
                {view.name === "discover" && <DiscoverView />}
                {view.name === "settings" && <SettingsView />}
              </motion.div>
            </AnimatePresence>
          </main>
        </div>
      </div>
      <AddGameModal />
      <Toaster
        theme="dark"
        position="bottom-right"
        toastOptions={{
          style: {
            background: "rgba(17,17,26,0.92)",
            border: "1px solid rgba(255,255,255,0.08)",
            backdropFilter: "blur(20px)",
            borderRadius: 16,
            fontFamily: "Inter Variable",
          },
        }}
      />
    </div>
  );
}

export default function App() {
  return (
    <StoreProvider>
      <Shell />
    </StoreProvider>
  );
}
