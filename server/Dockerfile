# The GEOS FujiNet apps' server as a container (fly.toml, or any container host). Python's standard library, and
# Pillow for Headlines' pictures.
# Build from server/ after `make -C platforms/atari packages` (the GEOS Store's programs in packages/<platform>/).
FROM python:3.13-slim
ENV PYTHONUNBUFFERED=1 PYTHONDONTWRITEBYTECODE=1
RUN pip install --no-cache-dir pillow==11.*
RUN useradd --uid 10001 --no-create-home --shell /usr/sbin/nologin geosnet
WORKDIR /srv
COPY geosnet ./geosnet
COPY serve.py feeds.toml leagues.toml reader.toml ./
COPY packages ./packages
USER geosnet
EXPOSE 8080
CMD ["python3", "serve.py", "--host", "0.0.0.0", "--port", "8080"]
