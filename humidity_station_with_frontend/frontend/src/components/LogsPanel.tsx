import type { LogItem } from '../lib/types';
import { formatDateTime } from '../lib/format';

interface LogsPanelProps {
  items: LogItem[];
}

export function LogsPanel({ items }: LogsPanelProps) {
  return (
    <div className="rounded-2xl border border-slate-800 bg-slate-900/80 p-5 shadow-lg shadow-slate-950/20">
      <div className="mb-4 flex items-center justify-between">
        <h3 className="text-lg font-semibold text-white">Логи</h3>
        <span className="text-sm text-slate-400">{items.length} записей</span>
      </div>
      <div className="max-h-[480px] overflow-auto rounded-xl border border-slate-800 bg-slate-950/60">
        <table className="min-w-full border-collapse text-sm">
          <thead className="sticky top-0 bg-slate-900/95 text-left text-slate-300">
            <tr>
              <th className="px-4 py-3 font-medium">Время</th>
              <th className="px-4 py-3 font-medium">Источник</th>
              <th className="px-4 py-3 font-medium">Уровень</th>
              <th className="px-4 py-3 font-medium">Сообщение</th>
            </tr>
          </thead>
          <tbody>
            {[...items].reverse().map((item, index) => (
              <tr key={`${item.ts}-${index}`} className="border-t border-slate-800 text-slate-200">
                <td className="px-4 py-3 whitespace-nowrap text-slate-400">{formatDateTime(item.ts)}</td>
                <td className="px-4 py-3 whitespace-nowrap">{item.source}</td>
                <td className="px-4 py-3 whitespace-nowrap">{item.level}</td>
                <td className="px-4 py-3">{item.message}</td>
              </tr>
            ))}
          </tbody>
        </table>
      </div>
    </div>
  );
}
