import { useCallback, useEffect, useMemo, useState } from 'react';
import { api } from './lib/api';
import type { LogItem, StateSnapshot, TelemetryPoint } from './lib/types';
import { ChartCard } from './components/ChartCard';
import { ControlPanel } from './components/ControlPanel';
import { LogsPanel } from './components/LogsPanel';
import { StatusCard } from './components/StatusCard';

const POLL_INTERVAL_MS = 4000;
const CHART_LIMIT = 60;
const LOG_LIMIT = 120;

function App() {
  const [state, setState] = useState<StateSnapshot | null>(null);
  const [soilHumidityPoints, setSoilHumidityPoints] = useState<TelemetryPoint[]>([]);
  const [temperaturePoints, setTemperaturePoints] = useState<TelemetryPoint[]>([]);
  const [lightPoints, setLightPoints] = useState<TelemetryPoint[]>([]);
  const [logs, setLogs] = useState<LogItem[]>([]);
  const [loading, setLoading] = useState(true);
  const [actionLoading, setActionLoading] = useState<string | null>(null);
  const [error, setError] = useState<string | null>(null);

  const loadDashboard = useCallback(async () => {
    try {
      const [stateData, humidityHistory, temperatureHistory, lightHistory, logsData] = await Promise.all([
        api.getState(),
        api.getHistory('soil_humidity', CHART_LIMIT),
        api.getHistory('temperature', CHART_LIMIT),
        api.getHistory('light', CHART_LIMIT),
        api.getLogs(LOG_LIMIT),
      ]);

      setState(stateData);
      setSoilHumidityPoints(humidityHistory.points);
      setTemperaturePoints(temperatureHistory.points);
      setLightPoints(lightHistory.points);
      setLogs(logsData.items);
      setError(null);
    } catch (err) {
      setError(err instanceof Error ? err.message : 'Не удалось загрузить данные');
    } finally {
      setLoading(false);
    }
  }, []);

  useEffect(() => {
    void loadDashboard();
    const timer = window.setInterval(() => {
      void loadDashboard();
    }, POLL_INTERVAL_MS);

    return () => window.clearInterval(timer);
  }, [loadDashboard]);

  const runAction = useCallback(async (key: string, action: () => Promise<unknown>) => {
    try {
      setActionLoading(key);
      await action();
      await loadDashboard();
    } catch (err) {
      setError(err instanceof Error ? err.message : 'Не удалось выполнить команду');
    } finally {
      setActionLoading(null);
    }
  }, [loadDashboard]);

  const mqttStatus = useMemo(() => {
    if (!state) return '—';
    return state.mqtt_connected ? 'Подключён' : 'Нет связи';
  }, [state]);

  return (
    <div className="min-h-screen bg-slate-950 text-slate-50">
      <div className="mx-auto max-w-7xl px-4 py-8 sm:px-6 lg:px-8">
        <div className="mb-8 flex flex-col gap-3 md:flex-row md:items-end md:justify-between">
          <div>
            <div className="text-sm uppercase tracking-[0.2em] text-sky-300">Smart Gardener</div>
            <h1 className="mt-2 text-3xl font-bold text-white">Панель управления установкой</h1>
            <p className="mt-2 max-w-2xl text-slate-400">
              Графики телеметрии, журнал событий и ручное управление насосом и фитолампой.
            </p>
          </div>
          <div className="rounded-2xl border border-slate-800 bg-slate-900/70 px-4 py-3 text-sm text-slate-300">
            MQTT: <span className={state?.mqtt_connected ? 'text-emerald-300' : 'text-rose-300'}>{mqttStatus}</span>
          </div>
        </div>

        {error ? (
          <div className="mb-6 rounded-2xl border border-rose-800 bg-rose-950/40 px-4 py-3 text-sm text-rose-200">
            {error}
          </div>
        ) : null}

        <div className="grid grid-cols-1 gap-4 sm:grid-cols-2 xl:grid-cols-4">
          <StatusCard title="Влажность почвы" value={state?.soil_humidity != null ? `${state.soil_humidity.toFixed(2)} %` : '—'} />
          <StatusCard title="Температура" value={state?.temperature != null ? `${state.temperature.toFixed(2)} °C` : '—'} />
          <StatusCard title="Освещённость" value={state?.light != null ? state.light.toFixed(3) : '—'} />
          <StatusCard
            title="Вода в баке"
            value={state?.water_present == null ? '—' : state.water_present ? 'Хватает' : 'Нет воды'}
            hint="Состояние приходит с устройства"
          />
        </div>

        <div className="mt-8 grid grid-cols-1 gap-6 xl:grid-cols-2">
          <ControlPanel
            title={`Насос · ${state?.pump_state ?? '—'}`}
            autoEnabled={Boolean(state?.pump_auto)}
            busy={actionLoading !== null || loading}
            onOn={() => runAction('pump-on', () => api.controlPump('on'))}
            onOff={() => runAction('pump-off', () => api.controlPump('off'))}
            onAuto={() => runAction('pump-auto', () => api.controlPump('auto'))}
          />
          <ControlPanel
            title={`Фитолампа · ${state?.lamp_state ?? '—'}`}
            autoEnabled={Boolean(state?.lamp_auto)}
            busy={actionLoading !== null || loading}
            onOn={() => runAction('lamp-on', () => api.controlLamp('on'))}
            onOff={() => runAction('lamp-off', () => api.controlLamp('off'))}
            onAuto={() => runAction('lamp-auto', () => api.controlLamp('auto'))}
          />
        </div>

        <div className="mt-8 grid grid-cols-1 gap-6 xl:grid-cols-2">
          <ChartCard title="График влажности почвы" unit="%" points={soilHumidityPoints} />
          <ChartCard title="График температуры" unit="°C" points={temperaturePoints} />
          <div className="xl:col-span-2">
            <ChartCard title="График освещённости" unit="0..1" points={lightPoints} />
          </div>
        </div>

        <div className="mt-8">
          <LogsPanel items={logs} />
        </div>
      </div>
    </div>
  );
}

export default App;
