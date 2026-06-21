export type MetricName = 'soil_humidity' | 'temperature' | 'light';

export interface TelemetryPoint {
  ts: string;
  value: number;
}

export interface LogItem {
  ts: string;
  level: string;
  source: string;
  message: string;
}

export interface StateSnapshot {
  mqtt_connected: boolean;
  soil_humidity: number | null;
  temperature: number | null;
  light: number | null;
  water_present: boolean | null;
  pump_state: string | null;
  lamp_state: string | null;
  system_status: Record<string, unknown> | null;
  pump_auto: boolean;
  lamp_auto: boolean;
}

export interface HistoryResponse {
  metric: MetricName;
  points: TelemetryPoint[];
}

export interface LogsResponse {
  items: LogItem[];
}
