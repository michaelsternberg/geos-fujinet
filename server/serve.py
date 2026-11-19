#!/usr/bin/python3
"""Server for the GEOS FujiNet apps (Headlines, Weather, Scores, GEOS Store), Python's standard library only.

    python3 server/serve.py [--host 0.0.0.0] [--port 8080] [--feeds server/feeds.toml] [--packages server/packages]

See server/README.md.
"""

import argparse
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from geosnet import app  # noqa: E402


def main():
    feeds, packages = app.default_paths()
    p = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    p.add_argument("--host", default=os.environ.get("HOST", "0.0.0.0"))
    p.add_argument("--port", type=int, default=int(os.environ.get("PORT", "8080")))
    p.add_argument("--feeds", default=feeds)
    p.add_argument("--packages", default=os.environ.get("PACKAGES", packages))
    args = p.parse_args()
    app.serve(args.host, args.port, args.feeds, args.packages)


if __name__ == "__main__":
    main()
