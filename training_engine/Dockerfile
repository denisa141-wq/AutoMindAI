FROM python:3.11-slim
ENV PYTHONDONTWRITEBYTECODE=1 PYTHONUNBUFFERED=1 AUTOMINDAI_TRAINING_ROOT=/var/lib/automindai-training
WORKDIR /app
ARG INSTALL_QLORA=0
COPY training_engine/requirements.txt /app/requirements.txt
COPY training_engine/requirements-ml.txt /app/requirements-ml.txt
COPY training_engine/requirements-qlora.txt /app/requirements-qlora.txt
RUN pip install --no-cache-dir -r /app/requirements-ml.txt \
    && if [ "$INSTALL_QLORA" = "1" ]; then pip install --no-cache-dir -r /app/requirements-qlora.txt; fi \
    && useradd --create-home --uid 10001 automindai \
    && mkdir -p /var/lib/automindai-training \
    && chown -R automindai:automindai /var/lib/automindai-training
COPY training_engine /app/training_engine
COPY tools/learning/agent_lightning/trajectory_export.py /app/tools/learning/agent_lightning/trajectory_export.py
USER automindai
EXPOSE 8765
CMD ["uvicorn", "training_engine.gateway.app:app", "--host", "127.0.0.1", "--port", "8765"]
