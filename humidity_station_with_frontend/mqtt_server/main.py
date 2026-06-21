import uvicorn

from app.api import app
from app.config import settings


if __name__ == "__main__":
    uvicorn.run(
        app,
        host=settings.http.host,
        port=settings.http.port,
    )