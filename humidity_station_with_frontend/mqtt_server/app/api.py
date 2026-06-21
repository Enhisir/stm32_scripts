from typing import Any, Literal

from fastapi import FastAPI, Query
from fastapi.middleware.cors import CORSMiddleware

from app.config import settings
from app.logic import logic
from app.models import ControlRequest, StateSnapshot
from app.mqtt_service import mqtt_service
from app.storage import state, utc_now_iso


app = FastAPI(title="Smart Gardener Backend", version="1.0.0")

app.add_middleware(
    CORSMiddleware,
    allow_origins=settings.http.cors_origins,
    allow_credentials=True,
    allow_methods=["*"],
    allow_headers=["*"],
)


@app.on_event("startup")
def on_startup() -> None:
    mqtt_service.start()


@app.on_event("shutdown")
def on_shutdown() -> None:
    mqtt_service.stop()


@app.get("/api/health")
def health() -> dict[str, Any]:
    return {
        "ok": True,
        "mqtt_connected": state.snapshot()["mqtt_connected"],
        "timestamp": utc_now_iso(),
    }


@app.get("/api/state", response_model=StateSnapshot)
def get_state() -> dict[str, Any]:
    return state.snapshot()


@app.get("/api/telemetry/latest")
def get_telemetry_latest() -> dict[str, Any]:
    snapshot = state.snapshot()
    return {
        "soil_humidity": snapshot["soil_humidity"],
        "temperature": snapshot["temperature"],
        "light": snapshot["light"],
        "water_present": snapshot["water_present"],
        "pump_state": snapshot["pump_state"],
        "lamp_state": snapshot["lamp_state"],
        "pump_auto": snapshot["pump_auto"],
        "lamp_auto": snapshot["lamp_auto"],
        "timestamp": utc_now_iso(),
    }


@app.get("/api/telemetry/history")
def get_telemetry_history(
    metric: Literal["soil_humidity", "temperature", "light"] = Query(...),
    limit: int = Query(300, ge=1, le=5000),
) -> dict[str, Any]:
    return {
        "metric": metric,
        "points": state.get_series(metric, limit),
    }


@app.get("/api/logs")
def get_logs(
    limit: int = Query(200, ge=1, le=2000),
) -> dict[str, Any]:
    return {
        "items": state.get_logs(limit),
    }


@app.post("/api/control/pump")
def control_pump(body: ControlRequest) -> dict[str, Any]:
    command = body.command

    if command == "auto":
        logic.set_pump_auto(True)
        return {"ok": True, "mode": "auto"}

    logic.set_pump_auto(False)
    mqtt_service.publish(settings.mqtt.topic_pump_cmd, command)
    state.add_log("info", "api", f"pump_manual:{command}")
    return {"ok": True, "mode": "manual", "command": command}


@app.post("/api/control/lamp")
def control_lamp(body: ControlRequest) -> dict[str, Any]:
    command = body.command

    if command == "auto":
        logic.set_lamp_auto(True)
        return {"ok": True, "mode": "auto"}

    logic.set_lamp_auto(False)
    mqtt_service.publish(settings.mqtt.topic_lamp_cmd, command)
    state.add_log("info", "api", f"lamp_manual:{command}")
    return {"ok": True, "mode": "manual", "command": command}


@app.post("/api/control/automation/pump/{enabled}")
def control_pump_automation(enabled: Literal["on", "off"]) -> dict[str, Any]:
    logic.set_pump_auto(enabled == "on")
    return {"ok": True, "pump_auto": enabled == "on"}


@app.post("/api/control/automation/lamp/{enabled}")
def control_lamp_automation(enabled: Literal["on", "off"]) -> dict[str, Any]:
    logic.set_lamp_auto(enabled == "on")
    return {"ok": True, "lamp_auto": enabled == "on"}