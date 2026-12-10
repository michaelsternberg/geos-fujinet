#!/usr/bin/env python3
"""FujiNet Books: the library's works (server/books.toml) fetched from Project Gutenberg once, into the SQLite file
the server reads (server/books.db, or BOOKS_DB): each one's EPUB3 with its pictures and its catalogue record (RDF).
Works already in the file are left as they are (--again: fetched again). A pause between works: PG asks robots
not to crawl, and this is a handful of downloads, once.

    tools/books_fetch.py [--again] [--db server/books.db] [--toml server/books.toml] [id ...]

Then it prints what the server will show for each: title, author, year and source (guessed from the transcriber's
note: check them, and put corrections in books.toml), words, chapters, pictures, and whether the cover is PG's.
"""
import argparse
import os
import sqlite3
import sys
import time
import tomllib
import urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
SERVER = os.path.join(HERE, "..", "server")
sys.path.insert(0, SERVER)
from geosnet import books  # noqa: E402

AGENT = "geosnet-books/1.0 (a one-time download of a few public-domain works)"
PAUSE = 3


def get(url):
    req = urllib.request.Request(url, headers={"User-Agent": AGENT})
    with urllib.request.urlopen(req, timeout=60) as r:
        return r.read()


def main():
    p = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    p.add_argument("--db", default=os.environ.get("BOOKS_DB", os.path.join(SERVER, "books.db")))
    p.add_argument("--toml", default=os.path.join(SERVER, "books.toml"))
    p.add_argument("--again", action="store_true")
    p.add_argument("ids", nargs="*", type=int)
    a = p.parse_args()
    with open(a.toml, "rb") as f:
        entries = tomllib.load(f).get("book", [])
    ids = a.ids or [e["id"] for e in entries]
    db = sqlite3.connect(a.db)
    db.execute("CREATE TABLE IF NOT EXISTS books (id INTEGER PRIMARY KEY, epub BLOB, rdf BLOB, fetched TEXT)")
    first = True
    for bid in ids:
        have = db.execute("SELECT 1 FROM books WHERE id = ?", (bid,)).fetchone()
        if have and not a.again:
            continue
        if not first:
            time.sleep(PAUSE)
        first = False
        print(f"{bid}: fetching", file=sys.stderr)
        epub = get(f"https://www.gutenberg.org/ebooks/{bid}.epub3.images")
        rdf = get(f"https://www.gutenberg.org/ebooks/{bid}.rdf")
        db.execute("INSERT OR REPLACE INTO books VALUES (?, ?, ?, datetime('now'))", (bid, epub, rdf))
        db.commit()
    db.close()
    library = books.Library(a.toml, a.db)
    for bid in ids:
        got = library.work(bid)
        if not got:
            print(f"{bid}: not in the library (books.toml) or not fetched")
            continue
        w, m = got
        chapters = sum(1 for b in w.blocks if b[0] == "H")
        pics = sum(1 for b in w.blocks if b[0] == "P")
        cover = "none (PG's made-up one)" if not m["cover"] else m["cover"][0]
        print(f"{bid}: {m['title']} / {m['author']} / {m['year'] or '?'} / {m['source'] or '-'} / "
              f"{w.words} words ({m['minutes']} min) / {chapters} chapters / {pics} pictures / cover: {cover}")
        if not m["year"]:
            print(f"    no year found: give it year = in books.toml (the library lists an author's works by year)")


if __name__ == "__main__":
    main()
