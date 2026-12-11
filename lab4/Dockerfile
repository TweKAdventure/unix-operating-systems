FROM python:3.13-slim AS base
ENV PYTHONUNBUFFERED=1 PYTHONDONTWRITEBYTECODE=1
WORKDIR /app
RUN pip install --no-cache-dir pika==1.3.2
COPY messaging.py ./
USER 10001:10001

FROM base AS api
USER root
RUN pip install --no-cache-dir Flask==3.1.3 waitress==3.0.2
COPY api.py ./
USER 10001:10001
CMD ["waitress-serve", "--listen=0.0.0.0:8080", "--threads=16", "api:app"]

FROM base AS worker
COPY worker.py ./
CMD ["python", "worker.py"]
