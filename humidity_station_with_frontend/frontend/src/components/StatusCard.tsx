import type { ReactNode } from 'react';

interface StatusCardProps {
  title: string;
  value: ReactNode;
  hint?: string;
}

export function StatusCard({ title, value, hint }: StatusCardProps) {
  return (
    <div className="rounded-2xl border border-slate-800 bg-slate-900/80 p-5 shadow-lg shadow-slate-950/20">
      <div className="text-sm text-slate-400">{title}</div>
      <div className="mt-2 text-2xl font-semibold text-white">{value}</div>
      {hint ? <div className="mt-2 text-xs text-slate-500">{hint}</div> : null}
    </div>
  );
}
