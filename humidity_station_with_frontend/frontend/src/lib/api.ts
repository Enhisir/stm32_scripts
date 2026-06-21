import type { HistoryResponse, LogsResponse, MetricName, StateSnapshot } from './types';

const API_BASE = import.meta.env.VITE_API_BASE_URL ?? 'http://localhost:8000';

async function request<T>(path: string, init?: RequestInit): Promise<T> {
  const response = await fetch(`${API_BASE}${path}`, {
    headers: {
      'Content-Type': 'application/json',
      ...(init?.headers ?? {}),
    },
    ...init,
  });

  if (!response.ok) {
    const text = await response.text();
    throw new Error(text || `HTTP ${response.status}`);
  }

  return response.json() as Promise<T>;
}

export const api = {
  getState(): Promise<StateSnapshot> {
    return request<StateSnapshot>('/api/state');
  },
  getHistory(metric: MetricName, limit = 60): Promise<HistoryResponse> {
    return request<HistoryResponse>(`/api/telemetry/history?metric=${metric}&limit=${limit}`);
  },
  getLogs(limit = 100): Promise<LogsResponse> {
    return request<LogsResponse>(`/api/logs?limit=${limit}`);
  },
  controlPump(command: 'on' | 'off' | 'auto'): Promise<{ ok: boolean }> {
    return request('/api/control/pump', {
      method: 'POST',
      body: JSON.stringify({ command }),
    });
  },
  controlLamp(command: 'on' | 'off' | 'auto'): Promise<{ ok: boolean }> {
    return request('/api/control/lamp', {
      method: 'POST',
      body: JSON.stringify({ command }),
    });
  },
};
