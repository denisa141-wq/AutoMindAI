FROM python:3.12-slim
WORKDIR /srv/automindai-memory
COPY requirements.txt .
RUN pip install --no-cache-dir -r requirements.txt
COPY app ./app
RUN mkdir -p /models/cache && chown -R 10001:10001 /models
ENV HF_HOME=/models/cache
EXPOSE 8766
USER 10001
CMD ["uvicorn","app.main:app","--host","0.0.0.0","--port","8766"]
