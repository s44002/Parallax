import { CheckCircle2, CircleAlert, FileText } from "lucide-react";
import { motion } from "motion/react";
import type { ReactNode } from "react";
import { Logo } from "../components/Logo";
import { Button, Kbd, SectionLabel } from "../components/ui";
import { useStore } from "../lib/store";

function StatusRow({ ok, title, detail }: { ok: boolean; title: string; detail: string }) {
  return (
    <div className="flex items-start gap-3 py-3">
      {ok ? <CheckCircle2 size={18} className="mt-0.5 text-emerald-300" /> : <CircleAlert size={18} className="mt-0.5 text-amber-300" />}
      <div>
        <div className="text-[13.5px] font-medium text-white/90">{title}</div>
        <div className="text-[12px] text-white/45">{detail}</div>
      </div>
    </div>
  );
}

function Panel({ children, delay = 0 }: { children: ReactNode; delay?: number }) {
  return (
    <motion.div initial={{ opacity: 0, y: 14 }} animate={{ opacity: 1, y: 0 }} transition={{ delay, type: "spring", stiffness: 180, damping: 24 }} className="glass rounded-[24px] p-6">
      {children}
    </motion.div>
  );
}

export function SettingsView() {
  const { boot, api } = useStore();
  return (
    <div className="mx-auto max-w-[860px] px-10 pb-16">
      <h1 className="mb-8 font-display text-[34px] font-semibold tracking-tight">Settings</h1>
      <div className="space-y-6">
        <Panel>
          <SectionLabel>3D system</SectionLabel>
          <div className="divide-y divide-white/[0.05]">
            <StatusRow ok={!!boot?.lenovoInstalled} title="Lenovo 3D Studio" detail={boot?.lenovoInstalled ? "Found. Parallax reuses its GameBridge add-on, depth shader and BOE weaver. Lenovo's files are never modified." : "Not found. Install Lenovo 3D Studio from Lenovo Vantage."} />
            <StatusRow ok={!!boot?.reshadeVersion} title="ReShade" detail={boot?.reshadeVersion ? `Official ${boot.reshadeVersion} with add-on support, from reshade.me. It hosts the Parallax panel (Insert); Shift+Insert opens ReShade's full menu.` : "Downloading the official build from reshade.me. Until then, games use Lenovo's build, which has no in-game menu or Parallax panel."} />
            <StatusRow ok={!!boot?.boeService} title="BOE 3D service" detail={boot?.boeService ? "Running. It handles eye tracking and switches the lenticular lens." : "Not running. Open Lenovo 3D Studio once to start it."} />
          </div>
        </Panel>

        <Panel delay={0.06}>
          <SectionLabel>In-game hotkeys</SectionLabel>
          <p className="mb-4 text-[12.5px] text-white/45">These come from Lenovo Game Engine's settings, so they stay the same across both apps. Change them there and Parallax picks them up.</p>
          <div className="grid grid-cols-2 gap-x-8 gap-y-2.5">
            <div className="flex items-center justify-between text-[13px]"><span className="text-white/90">Parallax 3D panel</span><Kbd>Insert</Kbd></div>
            <div className="flex items-center justify-between text-[13px]"><span className="text-white/70">Full ReShade menu</span><span className="flex gap-1"><Kbd>Shift</Kbd><Kbd>Insert</Kbd></span></div>
            {boot?.hotkeys.map((h) => (
              <div key={h.action} className="flex items-center justify-between text-[13px]">
                <span className="text-white/70">{h.action}</span>
                <span className="flex gap-1">{h.keys.map((k) => <Kbd key={k}>{k}</Kbd>)}</span>
              </div>
            ))}
          </div>
        </Panel>

        <Panel delay={0.12}>
          <SectionLabel>Troubleshooting</SectionLabel>
          <p className="mb-4 text-[12.5px] text-white/45">Every copy, launch and cleanup is logged.</p>
          <Button icon={<FileText size={15} />} onClick={() => api?.open_logs()}>Open log folder</Button>
        </Panel>

        <Panel delay={0.18}>
          <div className="flex items-center gap-5">
            <div className="scale-125"><Logo size={40} /></div>
            <div>
              <div className="stereo-text font-display text-[20px] font-semibold">Parallax</div>
              <div className="text-[12.5px] text-white/45">Version {boot?.version} · Glasses-free 3D for the Legion 9i BOE display</div>
            </div>
          </div>
        </Panel>
      </div>
    </div>
  );
}
