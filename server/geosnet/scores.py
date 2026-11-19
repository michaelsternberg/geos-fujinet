"""Scores for the GEOS Scores app, from ESPN's public site API (leagues.toml).

Only the league asked for is sent: the others' scores stay unseen (no spoilers), the menu just has their names and
how many games they have.

    GET /v1/scores?league=<id>&region=..   (no league: the region's first in season)
    SCORES|1
    LG|<id>|<name>|<games>                  the region's leagues in season (for the app's league menu)
    LEAGUE|<id>|<name>|<updated>|<times>    the one shown; <times>: the time zone its times are in ("ET")
    DAY|<date>                              then its games
    G|<game id>|<team>|<score>|<sep>|<score>|<team>|<status>
    ...
    ERR|<message>

<sep>: "@" (away @ home) or "v" (home v away) before a game, "-" once it has a score. The North American leagues
put the away team first, football (soccer) the home team.

    GET /v1/game?league=<id>&id=<game id>&region=..
    GAME|1
    HEAD|<team>|<score>|<sep>|<score>|<team>|<status>|<when>     full names, scoreboard order; no status before it
    COLS||1|2|3|T                           the line score: periods' names, then rows, a team's each
    ROW|<team>|<n>|<n>|..|<total>
    SEC|<heading>                           then its lines (scoring, leaders, where)
    TXT|<line>
"""

import concurrent.futures
import datetime
import json
import tomllib

from . import regional
from .text import ascii_text, field, record

API = "https://site.api.espn.com/apis/site/v2/sports/"
BACK, AHEAD = 3, 4          # days: the last game day this recent, the next this soon, for a league to be in season
SOCCER_AHEAD = 5            # football (soccer): every game day from BACK days ago to this many ahead (a matchday
                            # runs from Friday to Monday)
LIST_AHEAD = 7              # a week's or a matchday's list (NFL, the UEFA cups): games this soon
MAX_GAMES = 60
TEXT_MAX = 120
MAX_LINES = 30              # a game page's scoring lines at most

# the region's time zone for game times (zoneinfo when the system has it), and its name in the app
ZONES = {"us": ("America/New_York", -5, "ET"), "ca": ("America/Toronto", -5, "ET"),
         "uk": ("Europe/London", 0, "UK"), "eu": ("Europe/Berlin", 1, "CET")}


def load_leagues(path):
    with open(path, "rb") as f:
        return tomllib.load(f).get("league", [])


def zone(region):
    name, hours, label = ZONES.get(region, ZONES["us"])
    try:
        import zoneinfo
        return zoneinfo.ZoneInfo(name), label
    except Exception:       # no time zone data: a fixed offset (summer time an hour off)
        return datetime.timezone(datetime.timedelta(hours=hours)), label


def leagues_for(leagues, region):
    out = [lg for lg in leagues if region in lg.get("regions", []) or "all" in lg.get("regions", [])]
    return sorted(out, key=lambda lg: lg.get("order", 50))


def _ttl(day, today):
    """seconds to keep a scoreboard: today's (live games) briefly, past days long"""
    if day is None or day == today:
        return 60
    return 6 * 3600 if day < today else 1800


def _get(fetch, url, ttl):
    return json.loads(fetch(url, ttl))


def _day(fetch, base, board, d, today):
    """a day's games (the scoreboard itself when it's that day's)"""
    if d.isoformat() == (board.get("day") or {}).get("date"):
        return board.get("events", [])
    return _get(fetch, f"{base}?dates={d:%Y%m%d}", _ttl(d, today)).get("events", [])


def games_of(fetch, league, today):
    """A league's games around today (ESPN's scoreboard events), or [] when it's out of season."""
    base = API + league["path"] + "/scoreboard"
    board = _get(fetch, base, 300)
    lg = (board.get("leagues") or [{}])[0]
    if lg.get("calendarType") == "day":
        days = sorted({datetime.date.fromisoformat(c[:10]) for c in lg.get("calendar", []) if isinstance(c, str)})
        before = [d for d in days if today - datetime.timedelta(days=BACK) <= d < today]
        if league["sport"] == "soccer":     # the matchdays around today
            show = before + [d for d in days if today <= d <= today + datetime.timedelta(days=SOCCER_AHEAD)]
        else:       # a day's games: the last day's results, and today's or else the next day's
            after = [d for d in days if today < d <= today + datetime.timedelta(days=AHEAD)]
            show = before[-1:] + ([today] if today in days else after[:1])
        events = []
        for d in show:
            events += _day(fetch, base, board, d, today)
    else:       # weeks or a cup's phases: the scoreboard's own list (this week, this matchday), and the last days'
        lo = today - datetime.timedelta(days=BACK)
        hi = today + datetime.timedelta(days=LIST_AHEAD)
        events = [e for e in board.get("events", []) if lo <= regional.parse_iso(e["date"]).date() <= hi]
        if events:      # in season: the results of the days before (last week's, when the list moved on)
            for i in range(BACK, 0, -1):
                events += _day(fetch, base, board, today - datetime.timedelta(days=i), today)
    seen, out = set(), []
    for e in sorted(events, key=lambda e: e.get("date", "")):
        if e.get("id") not in seen:
            seen.add(e.get("id"))
            out.append(e)
    return out[:MAX_GAMES]


def _sides(comp, kind):
    """the two competitors in the scoreboard's order: away first (na), home first (soccer)"""
    teams = comp.get("competitors", [])
    home = next((t for t in teams if t.get("homeAway") == "home"), teams[0] if teams else {})
    away = next((t for t in teams if t is not home), {})
    return (away, home) if kind == "na" else (home, away)


def _status(event, tz, s):
    st = event.get("status", {}).get("type", {})
    if st.get("state") == "pre" and st.get("name") == "STATUS_SCHEDULED":
        when = regional.parse_iso(event["date"]).astimezone(tz)
        return "TBD" if st.get("detail", "").upper().endswith("TBD") else regional.time(when, s)
    return st.get("shortDetail") or st.get("description") or ""


def _sep(event, kind):
    if event.get("status", {}).get("type", {}).get("state") == "pre":
        return "@" if kind == "na" else "v"
    return "-"


def _abbr(t, lang, cs):
    team = t.get("team", {})
    return ascii_text(team.get("abbreviation") or team.get("shortDisplayName") or "?", lang, cs)


def scores_response(fetch, leagues, league_id, s, now=None):
    tz, label = zone(s["region"])
    now = now or datetime.datetime.now(datetime.timezone.utc)
    today = now.astimezone(tz).date()
    offered = leagues_for(leagues, s["region"])

    def one(lg):
        try:
            return lg, games_of(fetch, lg, today)
        except Exception:       # a league that fails is left out of the menu, not the whole answer
            return lg, None
    with concurrent.futures.ThreadPoolExecutor(8) as pool:
        results = list(pool.map(one, offered))
    lines = [record("SCORES", 1)]
    active = [(lg, games) for lg, games in results if games]
    for lg, games in active:
        lines.append(record("LG", lg["id"], lg["name"], len(games)))
    if not active:
        if results and all(g is None for _, g in results):
            raise RuntimeError("no league answered")
        lines.append(record("ERR", "No games these days"))
        return "\n".join(lines) + "\n"
    lg, games = next(((lg, g) for lg, g in active if lg["id"] == league_id), active[0])
    lines.append(record("LEAGUE", lg["id"], lg["name"], regional.stamp(now.astimezone(tz), s), label))
    lang, cs = s["lang"], s["charset"]
    day = None
    for e in games:
        d = regional.parse_iso(e["date"]).astimezone(tz).date()
        if d != day:
            day = d
            lines.append(record("DAY", regional.date(d, s)))
        comp = (e.get("competitions") or [{}])[0]
        a, b = _sides(comp, lg["kind"])
        pre = e.get("status", {}).get("type", {}).get("state") == "pre"
        lines.append(record("G", e.get("id", ""), _abbr(a, lang, cs), "" if pre else a.get("score", ""),
                            _sep(e, lg["kind"]), "" if pre else b.get("score", ""), _abbr(b, lang, cs),
                            ascii_text(_status(e, tz, s), lang, cs)))
    return "\n".join(lines) + "\n"


# the game's page

_ORD = {1: "1st", 2: "2nd", 3: "3rd"}


def _period(n, sport):
    if sport == "soccer":
        return {1: "1st half", 2: "2nd half"}.get(n, "ET")
    if sport == "hockey" and n > 3:
        return "OT" if n == 4 else "SO"
    if sport in ("football", "basketball") and n > 4:
        return "OT"
    if sport == "football" or sport == "basketball":
        return f"Q{n}"
    return _ORD.get(n, f"{n}th")


def _col(n, sport):
    if sport == "hockey" and n > 3:
        return "OT" if n == 4 else "SO"
    if sport in ("football", "basketball") and n > 4:
        return "OT"
    return str(n)


def game_response(fetch, leagues, league_id, game_id, s, now=None):
    lg = next((lg for lg in leagues if lg["id"] == league_id), None)
    if lg is None or not game_id.isdigit():
        raise ValueError("league or game")
    tz, label = zone(s["region"])
    now = now or datetime.datetime.now(datetime.timezone.utc)
    d = _get(fetch, f"{API}{lg['path']}/summary?event={game_id}", 60)
    lang, cs = s["lang"], s["charset"]

    def t(x):
        return ascii_text(x or "", lang, cs)
    comp = (d.get("header", {}).get("competitions") or [{}])[0]
    sport, kind = lg["sport"], lg["kind"]
    a, b = _sides(comp, kind)
    event = {"date": comp.get("date", ""), "status": comp.get("status", {})}
    pre = comp.get("status", {}).get("type", {}).get("state") == "pre"
    when = ""
    if comp.get("date"):
        start = regional.parse_iso(comp["date"]).astimezone(tz)
        when = f"{regional.date(start.date(), s)} {regional.time(start, s)} {label}"
    lines = [record("GAME", 1),
             record("HEAD", t(a.get("team", {}).get("displayName")), "" if pre else a.get("score", ""),
                    _sep(event, kind), "" if pre else b.get("score", ""), t(b.get("team", {}).get("displayName")),
                    "" if pre else t(_status(event, tz, s)), when)]
    rows = [[x.get("displayValue", str(x.get("value", ""))) for x in side.get("linescores", [])] for side in (a, b)]
    n = max(len(r) for r in rows)
    if n:
        lines.append(record("COLS", "", *[_col(i + 1, sport) for i in range(n)], "T"))
        for side, r in zip((a, b), rows):
            lines.append(record("ROW", _abbr(side, lang, cs), *(r + [""] * (n - len(r))), side.get("score", "")))
    abbr = {t_.get("team", {}).get("id"): _abbr(t_, lang, cs) for t_ in (a, b)}
    scoring = []
    if sport == "soccer":
        for k in d.get("keyEvents") or []:
            ty = k.get("type", {})
            what = ty.get("type", "")
            if "goal" in what or what == "red-card" or "penalty---scored" in what:
                who = ", ".join(p.get("athlete", {}).get("displayName", "") for p in k.get("participants", [])[:1])
                kind_ = "Red card" if what == "red-card" else ("Own goal" if "own" in what else ty.get("text", "Goal"))
                scoring.append(f"{k.get('clock', {}).get('displayValue', '')} "
                               f"{abbr.get(k.get('team', {}).get('id'), '')} {kind_}: {who}")
    elif sport != "basketball":     # (a basketball game's baskets are too many: its leaders instead)
        plays = d.get("scoringPlays") or [p for p in d.get("plays") or [] if p.get("scoringPlay")]
        for p in plays:
            team = p.get("team", {})
            ab = team.get("abbreviation") or abbr.get(team.get("id"), "")
            clock = p.get("clock", {}).get("displayValue", "") if sport != "baseball" else ""
            per = _period(p.get("period", {}).get("number", 0), sport)
            scoring.append(" ".join(x for x in (per, clock, ab, p.get("text", "")) if x))
    if scoring:
        lines.append(record("SEC", "Scoring" if sport != "soccer" else "Goals and red cards"))
        lines += [record("TXT", field(t(x), TEXT_MAX)) for x in scoring[:MAX_LINES]]
    leaders = []
    if sport in ("basketball", "football", "baseball"):
        order = [abbr.get(x.get("team", {}).get("id")) for x in (a, b)]
        for side in sorted(d.get("leaders") or [], key=lambda x: order.index(t(x.get("team", {}).get(
                "abbreviation", ""))) if t(x.get("team", {}).get("abbreviation", "")) in order else 2):
            ab = t(side.get("team", {}).get("abbreviation", ""))
            for c in (side.get("leaders") or [])[:3]:
                top = (c.get("leaders") or [{}])[0]
                if top:
                    leaders.append(f"{ab} {c.get('displayName', '').lower()}: "
                                   f"{top.get('athlete', {}).get('shortName', '')} {top.get('displayValue', '')}")
    if leaders:
        lines.append(record("SEC", "Season leaders" if pre else "Leaders"))
        lines += [record("TXT", field(t(x), TEXT_MAX)) for x in leaders]
    venue = d.get("gameInfo", {}).get("venue", {}).get("fullName")
    if venue:
        lines.append(record("SEC", "Where"))
        lines.append(record("TXT", field(t(venue), TEXT_MAX)))
    return "\n".join(lines) + "\n"
