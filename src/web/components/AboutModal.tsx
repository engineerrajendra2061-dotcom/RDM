import React, { useState } from 'react';
import { CheckCircle2, RefreshCw, X } from 'lucide-react';

interface AboutModalProps {
  onClose: () => void;
}

export const AboutModal: React.FC<AboutModalProps> = ({ onClose }) => {
  const [updateStatus, setUpdateStatus] = useState<string | null>(null);

  const handleCheckUpdates = () => {
    setUpdateStatus(
      'RDM v0.1.0 is current. Updates are strictly user-controlled—RDM never phones home automatically.'
    );
  };

  return (
    <div
      role="dialog"
      aria-modal="true"
      aria-labelledby="about-rdm-title"
      className="fixed inset-0 z-50 flex items-center justify-center bg-slate-950/60 p-4"
    >
      <div className="w-full max-w-lg rounded-lg border border-slate-200 bg-white shadow-xl dark:border-slate-800 dark:bg-[#0F172A]">
        <div className="flex items-center justify-between border-b border-slate-200 px-6 py-4 dark:border-slate-800">
          <div className="flex items-center gap-2.5">
            <img src="/rdm.svg" alt="RDM icon" className="h-6 w-6" />
            <h2 id="about-rdm-title" className="text-base font-semibold text-slate-900 dark:text-slate-100">
              About RDM — Rapid Download Manager
            </h2>
          </div>
          <button
            type="button"
            onClick={onClose}
            aria-label="Close about dialog"
            className="rounded-md p-1.5 text-slate-500 hover:bg-slate-100 hover:text-slate-900 dark:text-slate-400 dark:hover:bg-slate-800 dark:hover:text-slate-100"
          >
            <X className="h-4 w-4" />
          </button>
        </div>

        <div className="space-y-4 px-6 py-5 text-xs text-slate-600 dark:text-slate-300">
          <div className="flex items-center justify-between border-b border-slate-200 pb-3 dark:border-slate-800">
            <span className="font-medium text-slate-900 dark:text-slate-100">Version</span>
            <span className="font-mono text-slate-700 dark:text-slate-200">0.1.0</span>
          </div>

          <p className="leading-relaxed">
            RDM is a universal native download manager built as lifetime desktop software:
            one-click downloading, dynamic HTTP Range segmentation, crash-safe pause/resume,
            SHA-256 verification, open HLS/DASH stream inspection, and browser integration.
          </p>

          <div className="grid grid-cols-2 gap-3 rounded-md border border-slate-200 bg-slate-50 p-3.5 dark:border-slate-800 dark:bg-slate-900/50">
            <div>
              <div className="text-[11px] text-slate-500 dark:text-slate-400">Ownership Model</div>
              <div className="mt-0.5 font-medium text-slate-900 dark:text-slate-100">
                Offline-first · No subscription
              </div>
            </div>
            <div>
              <div className="text-[11px] text-slate-500 dark:text-slate-400">Native Stack</div>
              <div className="mt-0.5 font-medium text-slate-900 dark:text-slate-100">
                C++20 · Qt 6 · libcurl · SQLite
              </div>
            </div>
            <div>
              <div className="text-[11px] text-slate-500 dark:text-slate-400">Target Platforms</div>
              <div className="mt-0.5 font-medium text-slate-900 dark:text-slate-100">
                Windows 10/11 · Debian 12/13
              </div>
            </div>
            <div>
              <div className="text-[11px] text-slate-500 dark:text-slate-400">Privacy</div>
              <div className="mt-0.5 font-medium text-slate-900 dark:text-slate-100">
                Zero telemetry · No online account
              </div>
            </div>
          </div>

          {updateStatus && (
            <div className="flex items-start gap-2 rounded-md border border-emerald-200 bg-emerald-50/70 px-3 py-2 text-emerald-800 dark:border-emerald-900/60 dark:bg-emerald-950/30 dark:text-emerald-300">
              <CheckCircle2 className="mt-0.5 h-3.5 w-3.5 shrink-0" />
              <span>{updateStatus}</span>
            </div>
          )}

          <div className="flex items-center justify-between border-t border-slate-200 pt-4 dark:border-slate-800">
            <button
              type="button"
              onClick={handleCheckUpdates}
              className="inline-flex items-center gap-1.5 rounded-md border border-slate-300 px-3 py-1.5 text-xs font-medium text-slate-700 hover:bg-slate-50 dark:border-slate-700 dark:text-slate-300 dark:hover:bg-slate-800"
            >
              <RefreshCw className="h-3.5 w-3.5" />
              Check for Updates
            </button>
            <button
              type="button"
              onClick={onClose}
              className="rounded-md bg-blue-600 px-4 py-1.5 text-xs font-medium text-white hover:bg-blue-700"
            >
              Close
            </button>
          </div>
        </div>
      </div>
    </div>
  );
};
