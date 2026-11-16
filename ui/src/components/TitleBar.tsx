import { Minus, Square, X } from "lucide-react";
import { useStore } from "../lib/store";

export function TitleBar() {
  const { api } = useStore();
  const btn = "no-drag grid h-full w-12 place-items-center text-white/45 transition-colors hover:bg-white/[0.06] hover:text-white";
  return (
    <div className="pywebview-drag-region relative z-50 flex h-10 shrink-0 items-center justify-end" onDoubleClick={() => api?.window_toggle_maximize()}>
      <div className="flex h-full">
        <button className={btn} onClick={() => api?.window_minimize()} aria-label="Minimize">
          <Minus size={15} strokeWidth={1.75} />
        </button>
        <button className={btn} onClick={() => api?.window_toggle_maximize()} aria-label="Maximize">
          <Square size={12} strokeWidth={1.75} />
        </button>
        <button className={`${btn} hover:!bg-[#e5484d] hover:!text-white`} onClick={() => api?.window_close()} aria-label="Close">
          <X size={16} strokeWidth={1.75} />
        </button>
      </div>
    </div>
  );
}
