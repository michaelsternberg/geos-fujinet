#!/usr/bin/python3
"""Server for the GEOS FujiNet apps (Headlines, Weather, Scores, GEOS Store): Python's standard library, and Pillow
for Headlines' pictures (without it, no pictures).

    python3 server/serve.py [--host 0.0.0.0] [--port 8080] [--feeds server/feeds.toml] [--packages server/packages]
                            [--scores]

--scores (or SCORES=1) answers the Scores app, from ESPN's API: off by default, since ESPN refuses data-centre
addresses (fly.io's among them); a server at home gets its answers.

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
    p.add_argument("--scores", action="store_true", default=os.environ.get("SCORES") == "1",
                   help="answer the Scores app (ESPN refuses data-centre addresses)")
    args = p.parse_args()
    app.serve(args.host, args.port, args.feeds, args.packages, args.scores)


if __name__ == "__main__":
    main()
