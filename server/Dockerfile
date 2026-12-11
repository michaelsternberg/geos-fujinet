# The GEOS FujiNet apps' server as a container (fly.toml, or any container host). Python's standard library, and
# Pillow for Headlines' pictures (and with DejaVu's fonts the Reader's printing with pictures).
# Build from server/ after `make -C platforms/atari packages` (the GEOS Store's programs in packages/<platform>/).
FROM python:3.13-slim
ENV PYTHONUNBUFFERED=1 PYTHONDONTWRITEBYTECODE=1
RUN pip install --no-cache-dir pillow==11.*
# DejaVu's fonts: the Reader's printing with pictures (printout.py)
RUN apt-get update && apt-get install -y --no-install-recommends fonts-dejavu-core && rm -rf /var/lib/apt/lists/*
RUN useradd --uid 10001 --no-create-home --shell /usr/sbin/nologin geosnet
WORKDIR /srv
COPY geosnet ./geosnet
COPY serve.py feeds.toml leagues.toml reader.toml ./
COPY packages ./packages
# FujiNet Books' library: its list, the works' EPUBs (books.db: not in git, made by tools/books_fetch.py, so
# deploy from a checkout that has it) and covers of our own
COPY books.toml books.db ./
COPY covers ./covers
USER geosnet
EXPOSE 8080
CMD ["python3", "serve.py", "--host", "0.0.0.0", "--port", "8080"]
