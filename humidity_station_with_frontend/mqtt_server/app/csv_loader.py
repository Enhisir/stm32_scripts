from __future__ import annotations

import csv
from pathlib import Path
from threading import RLock

from app.config import settings


class CsvLogWriter:
    def __init__(self, path: str, enabled: bool = True) -> None:
        self.enabled = enabled
        self.path = Path(path)
        self.lock = RLock()

        if self.enabled:
            self._ensure_file()

    def _ensure_file(self) -> None:
        self.path.parent.mkdir(parents=True, exist_ok=True)

        if not self.path.exists():
            with self.path.open("w", newline="", encoding="utf-8") as f:
                writer = csv.writer(f)
                writer.writerow(["timestamp", "level", "source", "message"])

    def write(self, ts: str, level: str, source: str, message: str) -> None:
        if not self.enabled:
            return

        with self.lock:
            with self.path.open("a", newline="", encoding="utf-8") as f:
                writer = csv.writer(f)
                writer.writerow([ts, level, source, message])


csv_logger = CsvLogWriter(
    path=settings.logging.csv_path,
    enabled=settings.logging.csv_enabled,
)