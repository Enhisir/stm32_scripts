interface ControlPanelProps {
  title: string;
  autoEnabled: boolean;
  busy?: boolean;
  onOn: () => void;
  onOff: () => void;
  onAuto: () => void;
}

function Button({
  children,
  onClick,
  variant = 'default',
  disabled,
}: {
  children: string;
  onClick: () => void;
  variant?: 'default' | 'danger' | 'success';
  disabled?: boolean;
}) {
  const base = 'rounded-xl px-4 py-2 text-sm font-medium transition disabled:cursor-not-allowed disabled:opacity-50';
  const palette =
    variant === 'danger'
      ? 'bg-rose-500/20 text-rose-200 hover:bg-rose-500/30'
      : variant === 'success'
        ? 'bg-emerald-500/20 text-emerald-200 hover:bg-emerald-500/30'
        : 'bg-slate-800 text-slate-100 hover:bg-slate-700';

  return (
    <button className={`${base} ${palette}`} onClick={onClick} disabled={disabled}>
      {children}
    </button>
  );
}

export function ControlPanel({ title, autoEnabled, busy, onOn, onOff, onAuto }: ControlPanelProps) {
  return (
    <div className="rounded-2xl border border-slate-800 bg-slate-900/80 p-5 shadow-lg shadow-slate-950/20">
      <div className="mb-4 flex items-center justify-between">
        <h3 className="text-lg font-semibold text-white">{title}</h3>
        <span className={`rounded-full px-3 py-1 text-xs ${autoEnabled ? 'bg-sky-500/20 text-sky-200' : 'bg-slate-800 text-slate-300'}`}>
          {autoEnabled ? 'Авто' : 'Ручной'}
        </span>
      </div>
      <div className="flex flex-wrap gap-3">
        <Button onClick={onOn} variant="success" disabled={busy}>Включить</Button>
        <Button onClick={onOff} variant="danger" disabled={busy}>Выключить</Button>
        <Button onClick={onAuto} disabled={busy}>Авто</Button>
      </div>
    </div>
  );
}
