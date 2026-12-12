#!/usr/bin/env python3
"""FujiNet Books: choosing the library's works from Project Gutenberg's science fiction, fantasy and horror.

PG's catalogue, as it offers it for programs (its robot policy asks them not to crawl the site), is read into a
SQLite file of its own, and a page served on this computer shows it: covers, synopses, lengths, downloads, with
filters and sorting, and a box to tick for each work that goes in the library. The ticks are kept in the file.

    tools/books_catalog.py build    the two catalogue files fetched once (catalog/: pg_catalog.csv,
                                    rdf-files.tar.bz2; --fetch: again), the works chosen from them, catalog.db
                                    written (the ticks and notes already in it are kept)
    tools/books_catalog.py serve    the page, at http://localhost:8091/ (--port)
    tools/books_catalog.py csv      catalog/catalog.csv, for a spreadsheet
    tools/books_catalog.py toml     the ticked works not in server/books.toml yet, as its [[book]] entries

A work is in if it's a text whose subjects or bookshelves are science fiction, fantasy or horror (ghosts, the
supernatural, vampires, Cthulhu...). Its words are estimated from its plain text's size (PG's licence, about
19 KB, taken off; about 6 bytes a word: The Dunwich Horror's 123,217 bytes are its 17.4K words); reading minutes
at 250 words a minute, as the server's. Downloads: PG's count for the last 30 days. The synopsis is PG's
(machine-written). Covers are shown from gutenberg.org as the page is scrolled (as its own pages show them).
"""
import argparse
import csv
import html
import http.server
import json
import os
import re
import sqlite3
import sys
import tarfile
import tomllib
import urllib.request
import xml.etree.ElementTree as ET

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, "..")
DIR = os.path.join(ROOT, "catalog")
DB = os.path.join(DIR, "catalog.db")
TOML = os.path.join(ROOT, "server", "books.toml")
FEEDS = "https://www.gutenberg.org/cache/epub/feeds/"
AGENT = "geosnet-books/1.0 (catalogue download)"

LICENCE = 19000             # bytes of PG's header and licence in a plain text
BYTES_PER_WORD = 6
WPM = 250

GENRES = [                  # (tag, what in a subject or bookshelf says so)
    ("sf", re.compile(r"science.fiction|space (ships|flight|colonies|travel|stations|warfare|pirates)|"
                      r"interplanetary|time travel|outer space|life on other planets|robots", re.I)),
    ("fantasy", re.compile(r"fantas", re.I)),
    ("horror", re.compile(r"horror|ghost|supernatural|vampire|monsters|cthulhu|occultism -- fiction|weird", re.I)),
]
ISSUE = re.compile(r"periodicals", re.I)    # a magazine's whole issue: several works in one ebook

NS = {
    "rdf": "http://www.w3.org/1999/02/22-rdf-syntax-ns#",
    "dcterms": "http://purl.org/dc/terms/",
    "pgterms": "http://www.gutenberg.org/2009/pgterms/",
}
RES = "{%s}resource" % NS["rdf"]

sys.path.insert(0, os.path.join(ROOT, "server"))
from geosnet.books import title_case        # noqa: E402  (the library's titles: shown here as the app shows them)


def titles():
    """{id: title} set by hand in server/books.toml (read each time: an edit shows when the page is loaded)"""
    try:
        with open(TOML, "rb") as f:
            return {b["id"]: b["title"] for b in tomllib.load(f).get("book", []) if "title" in b}
    except OSError:
        return {}
ABOUT = "{%s}about" % NS["rdf"]

SCHEMA = """
CREATE TABLE IF NOT EXISTS works (
    id INTEGER PRIMARY KEY, title TEXT, authors TEXT, language TEXT, issued TEXT, subjects TEXT,
    shelves TEXT, genres TEXT, issue INTEGER, downloads INTEGER, words INTEGER, minutes INTEGER,
    summary TEXT, cover INTEGER, epub INTEGER,
    pick INTEGER NOT NULL DEFAULT 0, note TEXT NOT NULL DEFAULT ''
);
"""


def fetch(name, again):
    path = os.path.join(DIR, name)
    if again or not os.path.exists(path):
        print("fetching", FEEDS + name)
        req = urllib.request.Request(FEEDS + name, headers={"User-Agent": AGENT})
        with urllib.request.urlopen(req, timeout=600) as r, open(path + ".part", "wb") as f:
            while True:
                b = r.read(1 << 20)
                if not b:
                    break
                f.write(b)
        os.replace(path + ".part", path)
    return path


def genres_of(row):
    """its tags, from its subjects and bookshelves; PG's "Category: Science-Fiction & Fantasy" shelf only says it's
       one or the other (both tags, when nothing more says which)"""
    shelves = [s for s in row["Bookshelves"].split("; ") if not s.startswith("Category:")]
    text = row["Subjects"] + "; " + "; ".join(shelves)
    tags = [tag for tag, pat in GENRES if pat.search(text)]
    if not tags and "Category: Science-Fiction & Fantasy" in row["Bookshelves"]:
        tags = ["sf", "fantasy"]
    return tags


def rdf_facts(data):
    """(downloads, summary, plain text bytes, cover bytes, has an EPUB with pictures) from a work's RDF"""
    root = ET.fromstring(data)
    ebook = root.find("pgterms:ebook", NS)
    n = ebook.find("pgterms:downloads", NS)
    downloads = int(n.text) if n is not None else 0
    s = ebook.find("pgterms:marc520", NS)
    summary = (s.text or "").replace("(This is an automatically generated summary.)", "").strip() if s is not None else ""
    text = cover = 0
    epub = 0
    for f in ebook.findall("dcterms:hasFormat/pgterms:file", NS):
        url = f.get(ABOUT, "")
        e = f.find("dcterms:extent", NS)
        size = int(e.text) if e is not None else 0
        if url.endswith(".txt.utf-8") or (not text and url.endswith(".txt")):
            text = size
        elif url.endswith(".cover.medium.jpg"):
            cover = size
        elif url.endswith(".epub3.images") or url.endswith(".epub.images"):
            epub = 1
    return downloads, summary, text, cover, epub


def build(args):
    os.makedirs(DIR, exist_ok=True)
    cat = fetch("pg_catalog.csv", args.fetch)
    tar = fetch("rdf-files.tar.bz2", args.fetch)
    works = {}
    with open(cat, encoding="utf-8", newline="") as f:
        for row in csv.DictReader(f):
            if row["Type"] != "Text":
                continue
            g = genres_of(row)
            if g:
                works[int(row["Text#"])] = (row, g)
    print(len(works), "works: reading their records")
    facts = {}
    with tarfile.open(tar, "r:bz2") as t:
        for m in t:
            name = os.path.basename(m.name)
            if not (name.startswith("pg") and name.endswith(".rdf")):
                continue
            try:
                bid = int(name[2:-4])
            except ValueError:
                continue
            if bid in works:
                facts[bid] = rdf_facts(t.extractfile(m).read())
    db = sqlite3.connect(DB)
    db.executescript(SCHEMA)
    picked = {r[0] for r in db.execute("SELECT id FROM works WHERE pick")}
    if not picked and os.path.exists(TOML):       # (the library's works so far: ticked to begin with)
        with open(TOML, "rb") as f:
            for b in tomllib.load(f).get("book", []):
                db.execute("INSERT OR IGNORE INTO works (id, pick) VALUES (?, 1)", (b["id"],))
    for bid, (row, g) in works.items():
        downloads, summary, text, cover, epub = facts.get(bid, (0, "", 0, 0, 0))
        words = max(text - LICENCE, 0) // BYTES_PER_WORD if text else None
        db.execute("""INSERT INTO works (id, title, authors, language, issued, subjects, shelves, genres, issue,
                          downloads, words, minutes, summary, cover, epub) VALUES (?,?,?,?,?,?,?,?,?,?,?,?,?,?,?)
                      ON CONFLICT(id) DO UPDATE SET title=excluded.title, authors=excluded.authors,
                          language=excluded.language, issued=excluded.issued, subjects=excluded.subjects,
                          shelves=excluded.shelves, genres=excluded.genres, issue=excluded.issue,
                          downloads=excluded.downloads, words=excluded.words, minutes=excluded.minutes,
                          summary=excluded.summary, cover=excluded.cover, epub=excluded.epub""",
                   (bid, row["Title"].replace("\n", " "), row["Authors"], row["Language"], row["Issued"],
                    row["Subjects"], row["Bookshelves"], " ".join(g), 1 if ISSUE.search(row["Subjects"]) else 0,
                    downloads, words, (words + WPM // 2) // WPM if words else None, summary, cover, epub))
    db.execute("DELETE FROM works WHERE title IS NULL AND NOT pick")
    db.commit()
    n = db.execute("SELECT COUNT(*), SUM(language = 'en'), SUM(pick) FROM works").fetchone()
    print(f"{DB}: {n[0]} works, {n[1]} in English, {n[2]} ticked")


def rows(db, where="1"):
    db.row_factory = sqlite3.Row
    return [dict(r) for r in db.execute(f"SELECT * FROM works WHERE {where} ORDER BY id")]


def to_csv(args):
    db = sqlite3.connect(DB)
    out = os.path.join(DIR, "catalog.csv")
    rs = rows(db)
    with open(out, "w", encoding="utf-8", newline="") as f:
        w = csv.DictWriter(f, fieldnames=list(rs[0]))
        w.writeheader()
        w.writerows(rs)
    print(out, len(rs), "works")


def to_toml(args):
    have = set()
    if os.path.exists(TOML):
        with open(TOML, "rb") as f:
            have = {b["id"] for b in tomllib.load(f).get("book", [])}
    for r in rows(sqlite3.connect(DB), "pick"):
        if r["id"] in have:
            continue
        author = re.sub(r",? \d{3,4}\??-\d{0,4}\??|\s*\[.*?\]|\s*\(.*?\)", "", r["authors"].split("; ")[0])
        note = f" ({r['note']})" if r["note"] else ""
        print(f"\n[[book]]\nid = {r['id']:<15} # {r['title']}, {author}{note}")


PAGE = r"""<!DOCTYPE html>
<html lang="en"><head><meta charset="utf-8"><title>FujiNet Books: choosing the library</title>
<script>  /* the theme before the page draws: auto (the system's), light or dark */
document.documentElement.dataset.theme = localStorage.getItem("theme") || "auto";
</script>
<style>
:root { color-scheme: light; --fg: #222; --bg: #fafaf7; --head: #fff; --line: #ccc; --rule: #e4e4e0;
  --picked: #eef6e8; --img: #ddd; --muted: #555; --tag: #e6e6f4; --link: inherit; }
:root[data-theme=dark] { color-scheme: dark; --fg: #ddd; --bg: #16171a; --head: #1f2024; --line: #3a3b40;
  --rule: #2c2d31; --picked: #1f3320; --img: #333; --muted: #a0a0a8; --tag: #2f3048; }
@media (prefers-color-scheme: dark) {
  :root[data-theme=auto] { color-scheme: dark; --fg: #ddd; --bg: #16171a; --head: #1f2024; --line: #3a3b40;
    --rule: #2c2d31; --picked: #1f3320; --img: #333; --muted: #a0a0a8; --tag: #2f3048; }
}
body { font: 14px/1.4 system-ui, sans-serif; margin: 0; color: var(--fg); background: var(--bg); }
header { position: sticky; top: 0; background: var(--head); border-bottom: 1px solid var(--line); padding: 8px 12px; z-index: 1; }
#theme { float: right; }
header label { margin-right: 12px; white-space: nowrap; }
input[type=number] { width: 5em; }
#count { font-weight: 600; margin-left: 8px; }
main { padding: 8px 12px; }
.w { display: grid; grid-template-columns: 28px 96px 1fr; gap: 10px; padding: 10px 0; border-bottom: 1px solid var(--rule); }
.w.picked { background: var(--picked); }
.w img { width: 96px; min-height: 40px; background: var(--img); }
.t { font-weight: 600; font-size: 15px; }
.t a { color: inherit; }
.m { color: var(--muted); font-size: 13px; }
.s { margin-top: 4px; font-size: 13px; max-width: 75em; }
.tag { display: inline-block; font-size: 11px; padding: 0 5px; border-radius: 3px; background: var(--tag); margin-right: 3px; }
.note { width: 30em; font-size: 12px; margin-top: 4px; }
nav { margin: 12px 0; }
nav button { margin-right: 4px; }
</style></head><body>
<header>
  <button id="theme" title="The colours: the system's, light or dark"></button>
  <label>Find <input id="q" size="20" placeholder="title, author, synopsis"></label>
  <label><input type="checkbox" id="g_sf" checked> SF</label>
  <label><input type="checkbox" id="g_fantasy" checked> fantasy</label>
  <label><input type="checkbox" id="g_horror" checked> horror</label>
  <label>Language <select id="lang"><option value="en">English</option><option value="">any</option></select></label>
  <label>Minutes <input type="number" id="minlo" min="0"> to <input type="number" id="minhi" min="0"></label>
  <label><input type="checkbox" id="noissue" checked> no magazine issues</label>
  <label><input type="checkbox" id="epubonly" checked> EPUB with pictures</label>
  <label><input type="checkbox" id="onlypicked"> ticked only</label>
  <label>Sort <select id="sort">
    <option value="downloads">downloads</option><option value="title">title</option>
    <option value="authors">author</option><option value="minutes">length</option>
    <option value="issued">added to PG</option></select></label>
  <span id="count"></span>
</header>
<main><nav id="nav1"></nav><div id="list"></div><nav id="nav2"></nav></main>
<script>
const PER = 50;
let works = [], shown = [], page = 0;
const $ = id => document.getElementById(id);
const THEMES = {auto: "Theme: auto", light: "Theme: light", dark: "Theme: dark"};
$("theme").textContent = THEMES[document.documentElement.dataset.theme] || THEMES.auto;
$("theme").onclick = () => {
  const order = Object.keys(THEMES), now = document.documentElement.dataset.theme;
  const next = order[(order.indexOf(now) + 1) % order.length];
  document.documentElement.dataset.theme = next;
  localStorage.setItem("theme", next);
  $("theme").textContent = THEMES[next];
};
const esc = s => String(s ?? "").replace(/[&<>"]/g, c => ({"&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;"}[c]));

function filter() {
  const q = $("q").value.toLowerCase(), lang = $("lang").value;
  const lo = +$("minlo").value || 0, hi = +$("minhi").value || 1e9;
  const g = ["sf", "fantasy", "horror"].filter(t => $("g_" + t).checked);
  shown = works.filter(w =>
    (!lang || w.language === lang) &&
    (!$("noissue").checked || !w.issue) &&
    (!$("epubonly").checked || w.epub) &&
    (!$("onlypicked").checked || w.pick) &&
    (w.minutes == null || (w.minutes >= lo && w.minutes <= hi)) &&
    (w.genres || "").split(" ").some(t => g.includes(t)) &&
    (!q || (w.title + " " + w.authors + " " + w.summary).toLowerCase().includes(q)));
  const k = $("sort").value;
  shown.sort((a, b) => k === "downloads" ? b.downloads - a.downloads :
                       k === "minutes" ? (a.minutes ?? 1e9) - (b.minutes ?? 1e9) :
                       String(a[k]).localeCompare(String(b[k])));
  page = 0;
  draw();
}

function nav() {
  const pages = Math.ceil(shown.length / PER);
  let h = "";
  if (pages > 1) {
    h += `<button ${page ? "" : "disabled"} onclick="go(${page - 1})">previous</button>`;
    h += ` page ${page + 1} of ${pages} `;
    h += `<button ${page < pages - 1 ? "" : "disabled"} onclick="go(${page + 1})">next</button>`;
  }
  return h;
}
function go(p) { page = p; draw(); window.scrollTo(0, 0); }

function draw() {
  const ticked = works.filter(w => w.pick);
  const authors = new Set(ticked.map(w => w.authors.split("; ")[0]));
  $("count").textContent = `${shown.length} shown · ${ticked.length} ticked, by ${authors.size} authors`;
  $("nav1").innerHTML = $("nav2").innerHTML = nav();
  $("list").innerHTML = shown.slice(page * PER, page * PER + PER).map(w => `
    <div class="w ${w.pick ? "picked" : ""}" id="w${w.id}">
      <input type="checkbox" ${w.pick ? "checked" : ""} onchange="tick(${w.id}, this.checked)" title="in the library">
      <a href="https://www.gutenberg.org/ebooks/${w.id}" target="_blank">${w.cover ?
        `<img loading="lazy" src="https://www.gutenberg.org/cache/epub/${w.id}/pg${w.id}.cover.medium.jpg" alt="">` : ""}</a>
      <div>
        <div class="t"><a href="https://www.gutenberg.org/ebooks/${w.id}" target="_blank">${esc(w.title)}</a></div>
        <div class="m">${esc(w.authors)}</div>
        <div class="m">#${w.id} · ${w.minutes != null ? w.minutes + " min (" + Math.round(w.words / 1000) + "K words)" : "length unknown"}
          · ${w.downloads} downloads · added ${esc(w.issued)} · ${esc(w.language)}
          ${(w.genres || "").split(" ").map(t => `<span class="tag">${t}</span>`).join("")}</div>
        <div class="s">${esc(w.summary)}</div>
        <input class="note" placeholder="a note (it goes in books.toml)" value="${esc(w.note)}" onchange="note(${w.id}, this.value)">
      </div>
    </div>`).join("");
}

async function save(id, data) {
  const r = await fetch("/pick", {method: "POST", body: JSON.stringify({id, ...data})});
  if (!r.ok) alert("Not saved: " + r.status);
}
function tick(id, on) {
  const w = works.find(w => w.id === id);
  w.pick = on ? 1 : 0;
  $("w" + id).classList.toggle("picked", on);
  save(id, {pick: w.pick});
  const ticked = works.filter(w => w.pick);
  $("count").textContent = `${shown.length} shown · ${ticked.length} ticked, by ${new Set(ticked.map(w => w.authors.split("; ")[0])).size} authors`;
}
function note(id, text) { works.find(w => w.id === id).note = text; save(id, {note: text}); }

for (const el of document.querySelectorAll("header input, header select"))
  el.addEventListener(el.id === "q" ? "input" : "change", filter);
fetch("/works.json").then(r => r.json()).then(w => { works = w; filter(); });
</script></body></html>
"""


class Handler(http.server.BaseHTTPRequestHandler):
    def send(self, code, body, kind):
        b = body.encode("utf-8")
        self.send_response(code)
        self.send_header("Content-Type", kind)
        self.send_header("Content-Length", str(len(b)))
        self.end_headers()
        self.wfile.write(b)

    def do_GET(self):
        if self.path == "/":
            self.send(200, PAGE, "text/html; charset=utf-8")
        elif self.path == "/works.json":
            fields = "id, title, authors, language, issued, genres, issue, downloads, words, minutes, summary, " \
                     "cover, epub, pick, note"
            db = sqlite3.connect(DB)
            db.row_factory = sqlite3.Row
            rs = [dict(r) for r in db.execute(f"SELECT {fields} FROM works WHERE title IS NOT NULL")]
            own = titles()
            for r in rs:
                r["title"] = own.get(r["id"]) or title_case(r["title"])
            self.send(200, json.dumps(rs), "application/json")
        else:
            self.send(404, "not here", "text/plain")

    def do_POST(self):
        if self.path != "/pick":
            return self.send(404, "not here", "text/plain")
        d = json.loads(self.rfile.read(int(self.headers.get("Content-Length", 0))))
        db = sqlite3.connect(DB)
        if "pick" in d:
            db.execute("UPDATE works SET pick = ? WHERE id = ?", (1 if d["pick"] else 0, int(d["id"])))
        if "note" in d:
            db.execute("UPDATE works SET note = ? WHERE id = ?", (str(d["note"])[:200], int(d["id"])))
        db.commit()
        self.send(200, "ok", "text/plain")

    def log_message(self, *a):
        pass


def serve(args):
    if not os.path.exists(DB):
        sys.exit("no catalog.db yet: tools/books_catalog.py build")
    s = http.server.ThreadingHTTPServer(("127.0.0.1", args.port), Handler)
    print(f"http://localhost:{args.port}/  (Ctrl-C stops it)")
    s.serve_forever()


def main():
    p = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    sub = p.add_subparsers(dest="cmd", required=True)
    b = sub.add_parser("build")
    b.add_argument("--fetch", action="store_true", help="fetch PG's catalogue files again")
    s = sub.add_parser("serve")
    s.add_argument("--port", type=int, default=8091)
    sub.add_parser("csv")
    sub.add_parser("toml")
    args = p.parse_args()
    {"build": build, "serve": serve, "csv": to_csv, "toml": to_toml}[args.cmd](args)


if __name__ == "__main__":
    main()
