export function formatDateTime(value: string): string {
  return new Date(value).toLocaleString('ru-RU', {
    hour: '2-digit',
    minute: '2-digit',
    second: '2-digit',
    day: '2-digit',
    month: '2-digit',
  });
}

export function formatShortTime(value: string): string {
  return new Date(value).toLocaleTimeString('ru-RU', {
    hour: '2-digit',
    minute: '2-digit',
    second: '2-digit',
  });
}

export function metricLabel(metric: string): string {
  switch (metric) {
    case 'soil_humidity':
      return 'Влажность почвы';
    case 'temperature':
      return 'Температура';
    case 'light':
      return 'Освещённость';
    default:
      return metric;
  }
}
