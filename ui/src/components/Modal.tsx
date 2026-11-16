import * as Dialog from "@radix-ui/react-dialog";
import { X } from "lucide-react";
import { AnimatePresence, motion } from "motion/react";
import type { ReactNode } from "react";

export function Modal({
  open,
  onOpenChange,
  title,
  description,
  children,
  width = 560,
}: {
  open: boolean;
  onOpenChange: (v: boolean) => void;
  title: string;
  description?: string;
  children: ReactNode;
  width?: number;
}) {
  return (
    <Dialog.Root open={open} onOpenChange={onOpenChange}>
      <AnimatePresence>
        {open && (
          <Dialog.Portal forceMount>
            <Dialog.Overlay asChild forceMount>
              <motion.div
                className="fixed inset-0 z-[70] bg-black/60 backdrop-blur-md"
                initial={{ opacity: 0 }}
                animate={{ opacity: 1 }}
                exit={{ opacity: 0 }}
              />
            </Dialog.Overlay>
            <Dialog.Content asChild forceMount>
              <motion.div
                className="fixed left-1/2 top-1/2 z-[71] max-h-[86vh] overflow-hidden rounded-[26px] border border-white/10 bg-ink-850/95 shadow-[0_40px_120px_-20px_rgba(0,0,0,0.9)] outline-none"
                style={{ width, x: "-50%", y: "-50%" }}
                initial={{ opacity: 0, scale: 0.94, y: "-46%" }}
                animate={{ opacity: 1, scale: 1, y: "-50%" }}
                exit={{ opacity: 0, scale: 0.96, y: "-48%" }}
                transition={{ type: "spring", stiffness: 380, damping: 30 }}
              >
                <div className="pointer-events-none absolute inset-x-0 top-0 h-px bg-[image:var(--stereo)] opacity-60" />
                <div className="flex items-start justify-between px-7 pb-2 pt-7">
                  <div>
                    <Dialog.Title className="font-display text-[22px] font-semibold tracking-tight">{title}</Dialog.Title>
                    {description && <Dialog.Description className="mt-1 text-[13px] text-white/45">{description}</Dialog.Description>}
                  </div>
                  <Dialog.Close className="grid h-9 w-9 place-items-center rounded-full text-white/40 transition-colors hover:bg-white/[0.07] hover:text-white">
                    <X size={17} />
                  </Dialog.Close>
                </div>
                <div className="scroll-area max-h-[calc(86vh-90px)] px-7 pb-7 pt-3">{children}</div>
              </motion.div>
            </Dialog.Content>
          </Dialog.Portal>
        )}
      </AnimatePresence>
    </Dialog.Root>
  );
}

export function Field({ label, hint, children }: { label: string; hint?: string; children: ReactNode }) {
  return (
    <label className="block">
      <div className="mb-1.5 text-[12.5px] font-medium text-white/70">{label}</div>
      {children}
      {hint && <div className="mt-1.5 text-[11.5px] text-white/35">{hint}</div>}
    </label>
  );
}

export const inputClass =
  "h-11 w-full rounded-xl border border-white/[0.08] bg-white/[0.04] px-3.5 text-[13px] text-white outline-none transition-colors placeholder:text-white/25 focus:border-white/25 focus:bg-white/[0.06]";
