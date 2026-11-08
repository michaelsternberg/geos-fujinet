"""Weather from Open-Meteo (no key needed): place search and forecasts, formatted for the GEOS Weather app.

Responses (one record per line, fields separated by |):

    GEO|1                                   place search
    PLACE|<lat>|<lon>|<name, region, country code>
    ...

    WX|1                                    forecast
    LOC|<name>
    NOW|<icon>|<temperature>|<description>|<feels like>|<wind (and where from)>|<humidity>|<updated>
    GUST|<gusts>                            (Weather 1.1; older apps skip it)
    DAY|<icon>|<day>|<high>|<low>|<description>|<precipitation>|<chance>
    ... (days=N: N days from today, at most MAX_DAYS; without it the next 3 days, as Weather 1.0 shows them)

    ERR|<message>
"""

import datetime
import json
import urllib.parse

from . import regional
from .text import ascii_text, record

GEOCODE_URL = "https://geocoding-api.open-meteo.com/v1/search"
FORECAST_URL = "https://api.open-meteo.com/v1/forecast"

# WMO weather codes: icon name and description per language
ICONS = ("sun", "moon", "partly", "cloud", "fog", "drizzle", "rain", "snow", "storm")
_WMO = {
    0: ("sun", {"en": "Clear", "de": "Klar", "fr": "Dégagé", "es": "Despejado", "it": "Sereno",
                "pl": "Bezchmurnie", "cs": "Jasno"}),
    1: ("partly", {"en": "Mostly clear", "de": "Überwiegend klar", "fr": "Plutôt dégagé", "es": "Poco nuboso",
                   "it": "Poco nuvoloso", "pl": "Przeważnie bezchmurnie", "cs": "Skoro jasno"}),
    2: ("partly", {"en": "Partly cloudy", "de": "Teilweise bewölkt", "fr": "Partiellement nuageux",
                   "es": "Parcialmente nublado", "it": "Parzialmente nuvoloso",
                   "pl": "Częściowe zachmurzenie", "cs": "Polojasno"}),
    3: ("cloud", {"en": "Overcast", "de": "Bedeckt", "fr": "Couvert", "es": "Cubierto", "it": "Coperto",
                  "pl": "Pochmurno", "cs": "Zataženo"}),
    45: ("fog", {"en": "Fog", "de": "Nebel", "fr": "Brouillard", "es": "Niebla", "it": "Nebbia",
                 "pl": "Mgła", "cs": "Mlha"}),
    48: ("fog", {"en": "Freezing fog", "de": "Reifnebel", "fr": "Brouillard givrant", "es": "Niebla helada",
                 "it": "Nebbia gelata", "pl": "Mgła z szadzią", "cs": "Namrzající mlha"}),
    51: ("drizzle", {"en": "Light drizzle", "de": "Leichter Niesel", "fr": "Bruine légère", "es": "Llovizna",
                     "it": "Pioggerella", "pl": "Słaba mżawka", "cs": "Slabé mrholení"}),
    53: ("drizzle", {"en": "Drizzle", "de": "Nieselregen", "fr": "Bruine", "es": "Llovizna", "it": "Pioggerella",
                     "pl": "Mżawka", "cs": "Mrholení"}),
    55: ("drizzle", {"en": "Heavy drizzle", "de": "Starker Niesel", "fr": "Forte bruine", "es": "Llovizna densa",
                     "it": "Pioggerella fitta", "pl": "Gęsta mżawka", "cs": "Silné mrholení"}),
    56: ("drizzle", {"en": "Freezing drizzle", "de": "Gefrierender Niesel", "fr": "Bruine verglaçante",
                     "es": "Llovizna helada", "it": "Pioggerella gelata",
                     "pl": "Marznąca mżawka", "cs": "Mrznoucí mrholení"}),
    57: ("drizzle", {"en": "Freezing drizzle", "de": "Gefrierender Niesel", "fr": "Bruine verglaçante",
                     "es": "Llovizna helada", "it": "Pioggerella gelata",
                     "pl": "Marznąca mżawka", "cs": "Mrznoucí mrholení"}),
    61: ("rain", {"en": "Light rain", "de": "Leichter Regen", "fr": "Pluie faible", "es": "Lluvia ligera",
                  "it": "Pioggia debole", "pl": "Słaby deszcz", "cs": "Slabý déšť"}),
    63: ("rain", {"en": "Rain", "de": "Regen", "fr": "Pluie", "es": "Lluvia", "it": "Pioggia",
                  "pl": "Deszcz", "cs": "Déšť"}),
    65: ("rain", {"en": "Heavy rain", "de": "Starker Regen", "fr": "Forte pluie", "es": "Lluvia fuerte",
                  "it": "Pioggia forte", "pl": "Ulewny deszcz", "cs": "Silný déšť"}),
    66: ("rain", {"en": "Freezing rain", "de": "Gefrierender Regen", "fr": "Pluie verglaçante",
                  "es": "Lluvia helada", "it": "Pioggia gelata", "pl": "Marznący deszcz", "cs": "Mrznoucí déšť"}),
    67: ("rain", {"en": "Freezing rain", "de": "Gefrierender Regen", "fr": "Pluie verglaçante",
                  "es": "Lluvia helada", "it": "Pioggia gelata", "pl": "Marznący deszcz", "cs": "Mrznoucí déšť"}),
    71: ("snow", {"en": "Light snow", "de": "Leichter Schnee", "fr": "Neige faible", "es": "Nieve ligera",
                  "it": "Neve debole", "pl": "Słaby śnieg", "cs": "Slabé sněžení"}),
    73: ("snow", {"en": "Snow", "de": "Schnee", "fr": "Neige", "es": "Nieve", "it": "Neve",
                  "pl": "Śnieg", "cs": "Sněžení"}),
    75: ("snow", {"en": "Heavy snow", "de": "Starker Schnee", "fr": "Forte neige", "es": "Nevada fuerte",
                  "it": "Neve forte", "pl": "Intensywny śnieg", "cs": "Silné sněžení"}),
    77: ("snow", {"en": "Snow grains", "de": "Griesel", "fr": "Neige en grains", "es": "Granizo fino",
                  "it": "Neve granulosa", "pl": "Śnieg ziarnisty", "cs": "Sněhová zrna"}),
    80: ("rain", {"en": "Showers", "de": "Schauer", "fr": "Averses", "es": "Chubascos", "it": "Rovesci",
                  "pl": "Przelotne opady", "cs": "Přeháňky"}),
    81: ("rain", {"en": "Showers", "de": "Schauer", "fr": "Averses", "es": "Chubascos", "it": "Rovesci",
                  "pl": "Przelotne opady", "cs": "Přeháňky"}),
    82: ("rain", {"en": "Heavy showers", "de": "Starke Schauer", "fr": "Fortes averses", "es": "Chubascos fuertes",
                  "it": "Rovesci forti", "pl": "Silne przelotne opady", "cs": "Silné přeháňky"}),
    85: ("snow", {"en": "Snow showers", "de": "Schneeschauer", "fr": "Averses de neige", "es": "Chubascos de nieve",
                  "it": "Rovesci di neve", "pl": "Przelotny śnieg", "cs": "Sněhové přeháňky"}),
    86: ("snow", {"en": "Snow showers", "de": "Schneeschauer", "fr": "Averses de neige", "es": "Chubascos de nieve",
                  "it": "Rovesci di neve", "pl": "Przelotny śnieg", "cs": "Sněhové přeháňky"}),
    95: ("storm", {"en": "Thunderstorm", "de": "Gewitter", "fr": "Orage", "es": "Tormenta", "it": "Temporale",
                   "pl": "Burza", "cs": "Bouřka"}),
    96: ("storm", {"en": "Thunderstorm, hail", "de": "Gewitter, Hagel", "fr": "Orage, grêle",
                   "es": "Tormenta, granizo", "it": "Temporale, grandine",
                   "pl": "Burza z gradem", "cs": "Bouřka s kroupami"}),
    99: ("storm", {"en": "Thunderstorm, hail", "de": "Gewitter, Hagel", "fr": "Orage, grêle",
                   "es": "Tormenta, granizo", "it": "Temporale, grandine",
                   "pl": "Burza z gradem", "cs": "Bouřka s kroupami"}),
}
_LABELS = {
    "en": ("feels like", "wind", "humidity", "updated", "gusts"),
    "de": ("gefühlt", "Wind", "Feuchte", "Stand", "Böen"),
    "fr": ("ressenti", "vent", "humidité", "mis à jour", "rafales"),
    "es": ("sensación", "viento", "humedad", "actualizado", "rachas"),
    "it": ("percepita", "vento", "umidità", "aggiornato", "raffiche"),
    "pl": ("odczuwalna", "wiatr", "wilgotność", "aktualizacja", "porywy"),
    "cs": ("pocitově", "vítr", "vlhkost", "aktualizace", "nárazy"),
}

# where the wind comes from, 8 points from north clockwise, and no wind (under 1 km/h)
_COMPASS = {
    "en": ("N NE E SE S SW W NW", "calm"),
    "de": ("N NO O SO S SW W NW", "Windstille"),
    "fr": ("N NE E SE S SO O NO", "calme"),
    "es": ("N NE E SE S SO O NO", "calma"),
    "it": ("N NE E SE S SO O NO", "calmo"),
    "pl": ("N NE E SE S SW W NW", "cisza"),
    "cs": ("S SV V JV J JZ Z SZ", "bezvětří"),
}


def wind_text(kmh, degrees, s):
    """The wind with where it comes from: "NW 16 km/h", or calm."""
    points, calm = _COMPASS.get(s["lang"], _COMPASS["en"])
    if kmh is not None and kmh < 1:
        return calm
    speed = regional.wind(kmh, s)
    if degrees is None:
        return speed
    return f"{points.split()[round(degrees / 45) % 8]} {speed}"


def text(t, s):
    """Our own words (and Open-Meteo's place names) for the app: its language's ASCII, or GEOS-1."""
    return ascii_text(t, s["lang"], s["charset"])


def describe(code, is_day, lang):
    icon, names = _WMO.get(code, ("cloud", {"en": "?"}))
    if icon == "sun" and not is_day:
        icon = "moon"
    return icon, names.get(lang, names["en"])


def search(fetch, q, lang="en", count=8, charset="ascii"):
    """Places matching a name or postal code: list of (lat, lon, display name)."""
    q = q.strip()
    if len(q) < 2:
        return []
    url = GEOCODE_URL + "?" + urllib.parse.urlencode(
        {"name": q, "count": count, "language": lang if lang in regional.LANGS else "en",
         "format": "json"})
    data = json.loads(fetch(url))
    places = []
    for r in data.get("results") or []:
        parts = [r.get("name", "")]
        if r.get("admin1") and r.get("admin1") != r.get("name"):
            parts.append(r["admin1"])
        parts.append(r.get("country_code", ""))
        name = ascii_text(", ".join(p for p in parts if p), lang, charset)
        places.append((round(r["latitude"], 3), round(r["longitude"], 3), name))
    return places


def geo_response(fetch, q, s):
    places = search(fetch, q, s["lang"], charset=s["charset"])
    lines = [record("GEO", 1)]
    for lat, lon, name in places:
        lines.append(record("PLACE", lat, lon, name))
    if not places:
        lines.append(record("ERR", text({"de": "Kein Ort gefunden", "fr": "Aucun lieu trouvé",
                                    "es": "Ningún lugar encontrado", "it": "Nessun luogo trovato",
                                    "pl": "Nie znaleziono miejsca", "cs": "Místo nenalezeno"}
                                 .get(s["lang"], "No place found"), s)))
    return "\n".join(lines) + "\n"


MAX_DAYS = 16      # Open-Meteo's longest forecast


def forecast(fetch, lat, lon, days=4):
    url = FORECAST_URL + "?" + urllib.parse.urlencode({
        "latitude": lat, "longitude": lon, "timezone": "auto", "forecast_days": days,
        "current": "temperature_2m,apparent_temperature,relative_humidity_2m,weather_code,wind_speed_10m,"
                   "wind_direction_10m,wind_gusts_10m,is_day",
        "daily": "weather_code,temperature_2m_max,temperature_2m_min,precipitation_sum,"
                 "precipitation_probability_max",
    })
    return json.loads(fetch(url))


def weather_response(fetch, lat, lon, name, s, days=None):
    """days: that many days from today (1-MAX_DAYS); None: the 3 after today (older apps)"""
    if days is None:
        first, last = 1, 4
    else:
        first, last = 0, max(1, min(MAX_DAYS, days))
    data = forecast(fetch, lat, lon, max(last, 4))
    lang = s["lang"]
    labels = [text(t, s) for t in _LABELS.get(lang, _LABELS["en"])]
    cur = data["current"]
    icon, desc = describe(cur.get("weather_code"), cur.get("is_day", 1), lang)
    desc = text(desc, s)
    updated = datetime.datetime.fromisoformat(cur["time"])
    lines = [record("WX", 1), record("LOC", text(name, s))]
    lines.append(record(
        "NOW", icon, regional.temp(cur.get("temperature_2m"), s), desc,
        f"{labels[0]} {regional.temp(cur.get('apparent_temperature'), s)}",
        f"{labels[1]} {text(wind_text(cur.get('wind_speed_10m'), cur.get('wind_direction_10m'), s), s)}",
        f"{labels[2]} {cur.get('relative_humidity_2m', '?')}%",
        f"{labels[3]} {regional.time(updated, s)}"))
    if cur.get("wind_gusts_10m") is not None:
        lines.append(record("GUST", f"{labels[4]} {regional.wind(cur['wind_gusts_10m'], s)}"))
    d = data["daily"]
    chances = d.get("precipitation_probability_max") or [None] * len(d["time"])
    for i in range(first, min(last, len(d["time"]))):
        day = datetime.date.fromisoformat(d["time"][i])
        dicon, ddesc = describe(d["weather_code"][i], 1, lang)
        chance = chances[i]
        lines.append(record("DAY", dicon, regional.date(day, s), regional.temp(d["temperature_2m_max"][i], s),
                            regional.temp(d["temperature_2m_min"][i], s), text(ddesc, s),
                            regional.precip(d["precipitation_sum"][i], s),
                            "" if chance is None else f"{chance}%"))
    return "\n".join(lines) + "\n"
