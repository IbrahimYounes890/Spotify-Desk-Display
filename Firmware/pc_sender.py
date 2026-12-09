# Spotify Desk Display - simple PC sender
# Setup:  pip install requests Pillow
# Run:    python pc_sender_simple.py

import base64
import io
import time
import unicodedata
from datetime import datetime

import requests
from PIL import Image

# ---------- Settings ----------
LASTFM_API_KEY = "YOUR_NEW_LASTFM_API_KEY"   
LASTFM_USERNAME = "Magician890"
ESP32_IP = "10.0.0.77"        # the IP shown on the display / serial monitor
ART_SIZE = 120                # must match ART_SIZE in the .ino file
TEXT_LIMIT = 22               # longest text the screen can fit on one line
# ------------------------------

LASTFM_URL = "https://ws.audioscrobbler.com/2.0/"
ESP_URL = "http://" + ESP32_IP


def lastfm(method, **params):
    params["method"] = method
    params["user"] = LASTFM_USERNAME
    params["api_key"] = LASTFM_API_KEY
    params["format"] = "json"
    return requests.get(LASTFM_URL, params=params, timeout=8).json()


def clean(text):
    text = text.replace("’", "'")
    text = unicodedata.normalize("NFKD", text).encode("ascii", "ignore").decode()
    return text[:TEXT_LIMIT]


def get_art(track):
    url = track["image"][-1]["#text"]      
    if not url:
        return None
    picture = requests.get(url, timeout=8).content
    img = Image.open(io.BytesIO(picture)).convert("RGB")
    img = img.resize((ART_SIZE, ART_SIZE))
    buffer = io.BytesIO()
    img.save(buffer, format="JPEG", quality=70)   
    return base64.b64encode(buffer.getvalue()).decode()


def send_track(track):
    art = get_art(track)
    requests.post(ESP_URL + "/art", data=art or "none",
                  headers={"Content-Type": "text/plain"}, timeout=6)
    requests.post(ESP_URL + "/update", timeout=6, json={
        "track": clean(track["name"]),
        "artist": clean(track["artist"]["#text"]),
        "album": clean(track["album"]["#text"]),
        "playing": True,
    })


def send_stats():
    total = int(lastfm("user.getInfo")["user"]["playcount"])

    midnight = int(datetime.now().replace(hour=0, minute=0, second=0, microsecond=0).timestamp())
    recent = lastfm("user.getRecentTracks", limit=1, **{"from": midnight})
    today = int(recent["recenttracks"]["@attr"]["total"])

    artists = lastfm("user.getTopArtists", period="7day", limit=1)["topartists"]["artist"]
    top_artist = artists[0]["name"] if artists else ""

    requests.post(ESP_URL + "/update", timeout=6, json={
        "total": total,
        "today": today,
        "top_artist": clean(top_artist),
    })


# ---------- Main loop ----------
print("Watching Last.fm for", LASTFM_USERNAME)

last_song = ""       
state = ""            
last_stats_time = 0   

while True:
    try:
        track = lastfm("user.getRecentTracks", limit=1)["recenttracks"]["track"]
        if isinstance(track, list):          
            track = track[0]

        is_playing = track.get("@attr", {}).get("nowplaying") == "true"
        song = track["name"] + track["artist"]["#text"]

        if is_playing and (song != last_song or state != "playing"):
            print("Now playing:", track["name"])
            send_track(track)
            last_song = song
            state = "playing"

        elif not is_playing and state != "paused":
            print("Paused")
            requests.post(ESP_URL + "/update", json={"playing": False}, timeout=6)
            state = "paused"

        if time.time() - last_stats_time > 60:
            send_stats()
            last_stats_time = time.time()

    except Exception as e:
        print("Problem:", e)

    time.sleep(7)
