#!/usr/bin/env python3
"""Builds the demo content: the artwork in demo/art/ and the tables in core/demo_data.h.

The demo (armchairiptv --demo) is a made-up provider: invented channels, programmes, films and shows, so screenshots show a full app without
anyone's account or anyone's artwork. Everything here is invented; the pictures are drawn by this script (needs Pillow).

    python3 tools/make_demo.py          # rewrites demo/art/*.jpg and core/demo_data.h
"""
import colorsys, hashlib, math, os, random, sys, textwrap
from PIL import Image, ImageDraw, ImageFilter, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
ART = os.path.join(ROOT, "demo", "art")
FONT_B = os.path.join(ROOT, "fonts", "OpenSans-Bold.ttf")
FONT_R = os.path.join(ROOT, "fonts", "OpenSans-Regular.ttf")

# ---------------------------------------------------------------- the made-up content
LIVE_CATS = [(1, "News"), (2, "Entertainment"), (3, "Sport"), (4, "Movies"), (5, "Kids"), (6, "Documentary")]
# (name, category)
CHANNELS = [
    ("Harbour News 24", 1), ("Meridian World", 1), ("Capital Report", 1), ("Daybreak Live", 1),
    ("Northlight One", 2), ("Northlight Two", 2), ("Starling TV", 2), ("Kestrel Comedy", 2), ("Lumen Drama", 2),
    ("Summit Sport 1", 3), ("Summit Sport 2", 3), ("Pitchside", 3), ("Grand Prix Network", 3),
    ("Cinema Gold", 4), ("Midnight Movies", 4), ("Reel Classics", 4), ("Matinee", 4),
    ("Pebble TV", 5), ("Tinker Kids", 5), ("Cartoon Cove", 5),
    ("Wildlands", 6), ("Deep Time", 6), ("Atlas Explorer", 6), ("Makers", 6),
]
# programme pools by channel category: (title, description)
POOLS = {
    1: [("Morning Headlines", "The day's top stories, the weather and the travel news."),
        ("World Tonight", "Reports and analysis from correspondents around the globe."),
        ("Business Bulletin", "Markets, money and the companies in the news."),
        ("The Briefing", "A fast look at what matters today, with expert guests."),
        ("Newsroom Live", "Rolling coverage of the stories as they break."),
        ("Politics Today", "The latest from parliament and the campaign trail."),
        ("Weather Watch", "A detailed forecast for the week ahead."),
        ("Late Edition", "The day in review, and a first look at tomorrow's front pages."),
        ("Global Voices", "Interviews with the people shaping events."),
        ("Money Matters", "Practical advice on bills, savings and spending.")],
    2: [("The Big Quiz", "Three teams, ten rounds and one very large trophy."),
        ("Saturday Night Stage", "Live music, comedy and surprise guests from the studio."),
        ("Bake the House Down", "Amateur bakers face a tent full of impossible challenges."),
        ("Chatterbox", "Famous faces on the sofa, talking about everything."),
        ("Home Truths", "A family drama about secrets that refuse to stay buried."),
        ("Moving In", "Strangers share a flat and a very small kitchen."),
        ("The Talent Hunt", "Hopefuls perform for a panel of judges and a live audience."),
        ("Cooking for Eight", "One host, eight guests, a three-course meal and a time limit."),
        ("Night Court Comedy", "Stand-up from the best new voices."),
        ("Coastal Lives", "Following the people who work and live on the shoreline.")],
    3: [("Match of the Week", "Highlights and analysis from the weekend's biggest games."),
        ("Live: League Football", "Full coverage of tonight's league fixture."),
        ("Sports Desk", "News, interviews and results from every sport."),
        ("Grand Prix Qualifying", "The fight for pole position, with every lap analysed."),
        ("Cricket: Day Two", "Live from the ground, day two of the series decider."),
        ("The Rugby Show", "Previews, replays and the stories behind the scrums."),
        ("Tennis Centre Court", "Live coverage from the quarter-finals."),
        ("Cycling Classics", "The peloton takes on the cobbles."),
        ("Fight Night", "A full card from the arena."),
        ("Golf Final Round", "Everything from the last eighteen holes.")],
    4: [("Dead Air", "A late-night radio host hears something on the line that should not be there."),
        ("The Long Way Round", "Two old friends take one last road trip."),
        ("Cobalt Strike Force", "An elite team has four hours to stop a heist."),
        ("Weekend at the Lighthouse", "A wedding party is stranded by a storm."),
        ("Echo Station Nine", "The crew of a remote station find a signal from home."),
        ("Paper Boats", "A fisherman's daughter dreams of the mainland."),
        ("The Falcon Gambit", "A retired pilot takes one more job."),
        ("Black Ice", "A winter drive turns into a race against the weather."),
        ("The Clockwork Fox", "A young inventor and her mechanical friend save the village."),
        ("A Season of Rain", "Three generations under one roof as the river rises.")],
    5: [("Pebble & Pine", "Two small friends explore the big forest."),
        ("Rocket Rascals", "Four space cadets, one very wobbly rocket."),
        ("Story Time", "A bedtime tale read by a friendly voice."),
        ("Tinker Town", "Today the builders make a bridge."),
        ("Captain Crumb", "A pirate chef searches for the world's best biscuit."),
        ("The Mossy Hollow", "Woodland creatures solve a puzzle."),
        ("Paint Along", "Pick up a brush and make something colourful."),
        ("Counting Clouds", "Numbers and shapes with a sleepy cloud."),
        ("Little Explorers", "Bug hunting, rock pools and muddy boots."),
        ("Cartoon Club", "Short cartoons, back to back.")],
    6: [("Planet Pulse", "How the oceans, forests and skies keep the world running."),
        ("Wild Frontiers", "A year with the animals of the high plains."),
        ("Deep Time", "Fossils, rocks and the story of life on Earth."),
        ("Atlas Explorer", "A journey to the world's least visited places."),
        ("How It's Made", "From raw materials to finished product."),
        ("The Night Garden", "The secret life of a garden after dark."),
        ("Engineering Giants", "The biggest machines ever built."),
        ("Ancient Routes", "Following the trade roads of the past."),
        ("Tiny Worlds", "Life under the microscope."),
        ("Skyline", "The history of the city, from above.")],
}
# (name, year, category, rating, minutes, genre, director, cast, plot)
FILM_CATS = [(1, "Action"), (2, "Comedy"), (3, "Drama"), (4, "Sci-Fi"), (5, "Family"), (6, "Thriller")]
FILMS = [
    ("Iron Meridian", 2024, 1, 7.4, 118, "Action, Adventure", "Mara Hollis", "Tom Brandt, Ines Calder, Raj Mehta", "A courier carrying a stolen key crosses three borders with an entire army on her heels."),
    ("Last Run at Dusk", 2023, 1, 6.9, 104, "Action", "Pieter Wolk", "Dana Okafor, Luis Varga", "One night, one train and a crew that cannot afford to stop."),
    ("Cobalt Strike Force", 2022, 1, 6.5, 111, "Action, Thriller", "Anya Roth", "Jonas Keene, Mei Tanaka, Ollie Grant", "An elite team has four hours to stop a heist inside the world's safest vault."),
    ("Redline Harbour", 2025, 1, 7.1, 109, "Action, Crime", "Cormac Doyle", "Nina Vance, Eli Rowan", "A port inspector uncovers a smuggling ring and a conspiracy that runs far above her pay grade."),
    ("Silent Vector", 2021, 1, 6.2, 98, "Action, Sci-Fi", "Hana Sato", "Ben Ashby, Rosa Delgado", "A pilot, a damaged ship and a countdown nobody wants to hear."),
    ("The Falcon Gambit", 2026, 1, 7.8, 126, "Action, Adventure", "Mara Hollis", "Tom Brandt, Yusuf Aziz, Clara Finch", "A retired pilot takes one last job, and discovers who really hired her."),
    ("Weekend at the Lighthouse", 2024, 2, 7.0, 96, "Comedy", "Gwen Archer", "Sam Pryce, Lola Reyes, Hugo Marsh", "A wedding party is stranded by a storm with a very strange caretaker."),
    ("Awkward Hour", 2023, 2, 6.4, 91, "Comedy, Romance", "Theo Lang", "Priya Nair, Max Holloway", "Two strangers get stuck in a lift, then in each other's lives."),
    ("The Great Biscuit Heist", 2022, 2, 7.3, 99, "Comedy, Crime", "Gwen Archer", "Ollie Grant, Fran Delacroix, Bo Lindqvist", "The nation's favourite biscuit recipe has been stolen, and the village will find the thief."),
    ("Plus One", 2025, 2, 6.8, 102, "Comedy, Romance", "Ruth Calloway", "Eve Landry, Kai Brooks", "She needs a date for the wedding of the year. He needs a place to stay."),
    ("Two Left Feet", 2021, 2, 6.1, 93, "Comedy", "Theo Lang", "Dev Anand, Mia Strand", "A dance contest, an injured partner and a very reluctant substitute."),
    ("Noodle Wars", 2026, 2, 7.5, 107, "Comedy", "Akira Moon", "Lin Zhao, Carlos Vega, Beth Murray", "Two rival noodle stalls, one street, and a food festival to settle it all."),
    ("The Quiet Orchard", 2023, 3, 8.1, 121, "Drama", "Ingrid Solberg", "Helen Fairweather, Tomas Ruiz", "A widow decides whether to sell the family orchard, and what to keep."),
    ("Paper Boats", 2024, 3, 7.9, 114, "Drama", "Ingrid Solberg", "Amara Diallo, Jack Pellew", "A fisherman's daughter dreams of the mainland and what she would leave behind."),
    ("A Season of Rain", 2022, 3, 7.6, 130, "Drama", "Marcus Bell", "Ada Okoro, Felix Hartmann, June Wilder", "Three generations share one roof as the river rises."),
    ("Ember & Ash", 2025, 3, 7.7, 117, "Drama, Romance", "Lucia Ferrante", "Oscar Dunne, Isla Rennick", "Two firefighters, one hard winter and an old promise."),
    ("The Long Way Round", 2021, 3, 7.2, 108, "Drama, Adventure", "Marcus Bell", "Walter Pike, Sunita Rao", "Two old friends take one last road trip across the country."),
    ("Salt and Honey", 2026, 3, 8.3, 125, "Drama", "Lucia Ferrante", "Camille Aubert, Idris Cole, Nora Hale", "A restaurant, a family and the recipe that holds them together."),
    ("Orbital Drift", 2025, 4, 7.5, 123, "Sci-Fi, Adventure", "Kenji Arai", "Maya Lindgren, Terrence Boyd, Ola Berg", "When the station's engines fail, the crew has eleven days of air."),
    ("The Glass Planet", 2024, 4, 8.0, 135, "Sci-Fi", "Dr. Elena Voss", "Joon Park, Hattie Cross", "A survey team finds a world where the oceans are solid and the sky sings."),
    ("Echo Station Nine", 2023, 4, 7.0, 112, "Sci-Fi, Mystery", "Kenji Arai", "Noor Haddad, Pavel Novak", "The crew of a remote outpost receives a signal from home, sent years ago."),
    ("Neon Tide", 2022, 4, 6.7, 106, "Sci-Fi, Crime", "Vera Lund", "Rex Calloway, Imani Shaw", "A detective in a flooded city hunts a thief who steals memories."),
    ("Beyond the Static", 2026, 4, 7.6, 119, "Sci-Fi, Thriller", "Dr. Elena Voss", "Alma Quist, Ravi Menon", "A radio astronomer hears something answering back."),
    ("Parallel Dawn", 2021, 4, 6.3, 101, "Sci-Fi", "Vera Lund", "Greta Holm, Sol Mercer", "A morning that keeps repeating, but never in the same way."),
    ("Pip and the Paper Moon", 2024, 5, 7.4, 88, "Animation, Family", "Bea Whitlock", "Voices of Lily Hart, Sam Obi", "A small mouse sets out to fetch the moon, which has fallen into the pond."),
    ("The Clockwork Fox", 2023, 5, 7.6, 92, "Animation, Family", "Bea Whitlock", "Voices of Ada Quinn, Rory Finch", "A young inventor and her mechanical friend save the village."),
    ("Mossy Hollow", 2022, 5, 6.9, 85, "Animation, Family", "Joel Trent", "Voices of Tess Wilder, Ben Okoye", "Woodland creatures solve the mystery of the missing acorns."),
    ("Captain Crumb", 2025, 5, 7.1, 90, "Animation, Comedy", "Joel Trent", "Voices of Hugo Marsh, Lola Reyes", "A pirate chef searches the seven seas for the perfect biscuit."),
    ("The Star Collectors", 2021, 5, 7.2, 94, "Animation, Adventure", "Bea Whitlock", "Voices of Nia Lamb, Theo Park", "Two siblings climb the tallest hill to catch a shooting star."),
    ("Lantern Island", 2026, 5, 7.8, 97, "Animation, Fantasy", "Mina Koh", "Voices of Esme Grey, Dario Vitale", "On an island where the lights keep going out, one child finds out why."),
    ("Dead Air", 2023, 6, 7.3, 105, "Thriller, Mystery", "Anya Roth", "Cleo Barrett, Nils Ahlberg", "A late-night radio host hears something on the line that should not be there."),
    ("The Ninth Floor", 2024, 6, 7.0, 110, "Thriller", "Cormac Doyle", "Maeve Lindsay, Tariq Bashir", "The lift stops at a floor that is not on the building plans."),
    ("Cold Signal", 2022, 6, 6.6, 99, "Thriller, Sci-Fi", "Hana Sato", "Dmitri Volkov, Joy Ellis", "A polar base loses contact with the world, then with itself."),
    ("Whisper Lane", 2025, 6, 7.2, 107, "Thriller, Drama", "Ruth Calloway", "Faye Morton, Anders Lie", "A new neighbour knows far too much about the street."),
    ("Black Ice", 2021, 6, 6.4, 96, "Thriller", "Pieter Wolk", "Rhys Penn, Carla Moretti", "A winter drive turns into a race against the weather, and one other car."),
    ("The Understudy", 2026, 6, 7.9, 114, "Thriller, Drama", "Lucia Ferrante", "Sophie Bright, Alan Gough", "On opening night the star vanishes, and the understudy gets her part."),
]
SHOW_CATS = [(1, "Drama"), (2, "Comedy"), (3, "Crime"), (4, "Sci-Fi & Fantasy"), (5, "Documentary"), (6, "Kids")]
# (name, year, category, rating, seasons, genre, cast, plot, hero)
SHOWS = [
    ("Harbour Lights", 2021, 1, 8.4, 3, "Drama", "Helen Fairweather, Tomas Ruiz, Amara Diallo", "Life in a fishing town where everyone knows everything, and still keeps secrets.", "Marnie"),
    ("The Winter Court", 2023, 1, 8.1, 2, "Drama, History", "Idris Cole, Nora Hale, Felix Hartmann", "Ambition and betrayal at a royal court one hard winter.", "Elinor"),
    ("Brightwater", 2022, 1, 7.7, 2, "Drama", "Ada Okoro, Oscar Dunne", "Two families, one lake house and a summer that changes everything.", "Jess"),
    ("Flat Share", 2020, 2, 7.9, 4, "Comedy", "Sam Pryce, Priya Nair, Hugo Marsh", "Four unlikely housemates, one bathroom.", "Dev"),
    ("Break Room", 2022, 2, 7.5, 3, "Comedy", "Lola Reyes, Max Holloway, Fran Delacroix", "The best conversations in the building happen next to the kettle.", "Lola"),
    ("Pop-Up", 2024, 2, 7.2, 2, "Comedy", "Kai Brooks, Beth Murray", "A shop that is somewhere new every week, and never ready.", "Kai"),
    ("Inspector Marlowe", 2019, 3, 8.2, 3, "Crime, Drama", "Walter Pike, Eve Landry, Rex Calloway", "A weary inspector and a sharp-eyed constable solve the town's strangest cases.", "Marlowe"),
    ("Night Shift Detectives", 2023, 3, 7.6, 2, "Crime", "Joy Ellis, Dmitri Volkov", "When the city sleeps, the night shift gets to work.", "Joy"),
    ("The Fenwick Files", 2022, 3, 7.8, 2, "Crime, Mystery", "Greta Holm, Sol Mercer, Alan Gough", "A retired archivist reopens the cases that were never closed.", "Fenwick"),
    ("Starfall Colony", 2024, 4, 8.0, 2, "Sci-Fi, Drama", "Maya Lindgren, Terrence Boyd, Noor Haddad", "The first settlers of a distant world find they are not alone.", "Maya"),
    ("The Hollow Signal", 2020, 4, 8.5, 3, "Sci-Fi, Mystery", "Alma Quist, Ravi Menon", "A signal from the deep sea changes how a small team sees the world.", "Alma"),
    ("Planet Pulse", 2023, 5, 8.8, 2, "Documentary", "Narrated by Dr. Ruth Alder", "How the oceans, forests and skies keep the world running.", "the planet"),
    ("Wild Frontiers", 2021, 5, 8.6, 3, "Documentary", "Narrated by Callum Reid", "A year with the animals of the high plains, in every season.", "the herd"),
    ("Pebble & Pine", 2022, 6, 7.9, 2, "Animation, Kids", "Voices of Lily Hart, Sam Obi", "Two small friends explore the big forest.", "Pebble"),
    ("Rocket Rascals", 2023, 6, 7.1, 2, "Animation, Kids", "Voices of Tess Wilder, Ben Okoye", "Four space cadets and one very wobbly rocket.", "Rocky"),
]
ADJ = ["Silent", "Broken", "Golden", "Hidden", "Last", "Second", "Winter", "Burning", "Paper", "Distant", "Quiet", "Crooked", "Midnight", "Open", "Lost", "Final"]
NOUN = ["Harbour", "Promise", "Letter", "Garden", "Bridge", "Signal", "Mirror", "Orchard", "Tide", "Door", "Key", "Lantern", "Road", "Secret", "Season", "Witness"]
EP_PLOTS = [
    "{h} faces a choice that could change everything.",
    "An unexpected visitor arrives, and old questions come with them.",
    "{h} learns the truth about {n2}, and not everyone is pleased.",
    "A storm cuts everyone off, and tempers rise along with the water.",
    "{h} makes a plan. Nothing goes to plan.",
    "A long-kept secret finally comes out.",
    "The past catches up with {h}.",
    "Everything comes together, and some things fall apart.",
]
STREAMS = [
    "https://test-streams.mux.dev/x36xhzz/x36xhzz.m3u8",
    "https://devstreaming-cdn.apple.com/videos/streaming/examples/bipbop_4x3/bipbop_4x3_variant.m3u8",
    "https://bitdash-a.akamaihd.net/content/sintel/hls/playlist.m3u8",
    "https://bitdash-a.akamaihd.net/content/MI201109210084_1/m3u8s/f08e80da-bf1d-4e3d-8899-f0f6155f6efa.m3u8",
    "https://test-streams.mux.dev/tos_ismc/main.m3u8",
]

# ---------------------------------------------------------------- drawing
def rng_for(*parts):
    return random.Random(int(hashlib.sha1("|".join(map(str, parts)).encode()).hexdigest()[:12], 16))

def hsv(h, s, v):
    r, g, b = colorsys.hsv_to_rgb(h % 1.0, max(0, min(1, s)), max(0, min(1, v)))
    return (int(r * 255), int(g * 255), int(b * 255))

def gradient(w, h, top, bottom):
    img = Image.new("RGB", (w, h))
    px = img.load()
    for y in range(h):
        t = y / max(1, h - 1)
        c = tuple(int(top[i] + (bottom[i] - top[i]) * t) for i in range(3))
        for x in range(w):
            px[x, y] = c
    return img

def lerp(a, b, t):
    return tuple(int(a[i] + (b[i] - a[i]) * t) for i in range(3))

def motif(w, h, key):
    """The picture behind a poster or backdrop: always the same for the same key."""
    r = rng_for("art", key)
    hue = r.random()
    kind = int(hashlib.sha1(key.encode()).hexdigest()[:4], 16) % 6
    sat = 0.55 + r.random() * 0.3
    sky_t, sky_b = hsv(hue, sat, 0.22 + r.random() * 0.15), hsv(hue + 0.06 + r.random() * 0.06, sat * 0.9, 0.75 + r.random() * 0.2)
    if kind in (0, 3):
        img = gradient(w, h, sky_t, sky_b)
    elif kind == 4:
        img = gradient(w, h, hsv(hue, 0.6, 0.05), hsv(hue + 0.05, 0.6, 0.25))
    else:
        img = gradient(w, h, hsv(hue + 0.5, 0.5, 0.18), hsv(hue, sat, 0.7))
    d = ImageDraw.Draw(img, "RGBA")
    acc = hsv(hue + 0.12, 0.35, 1.0)
    if kind == 0:  # sun over hills
        cx, cy, rr = int(w * (0.3 + r.random() * 0.4)), int(h * 0.45), int(min(w, h) * 0.2)
        d.ellipse([cx - rr, cy - rr, cx + rr, cy + rr], fill=acc + (255,))
        for layer in range(4):
            base = int(h * (0.55 + layer * 0.1))
            col = lerp(sky_b, (5, 8, 20), 0.35 + layer * 0.18)
            pts = [(0, h)]
            n = 8
            ph = r.random() * 6
            for i in range(n + 1):
                x = int(w * i / n)
                y = base - int((math.sin(ph + i * (0.9 + layer * 0.3)) + 1) * h * (0.05 + 0.02 * (3 - layer)))
                pts.append((x, y))
            pts.append((w, h))
            d.polygon(pts, fill=col + (255,))
    elif kind == 1:  # big soft circles
        for _ in range(7):
            rr = int(min(w, h) * (0.15 + r.random() * 0.35))
            cx, cy = r.randint(0, w), r.randint(0, int(h * 0.8))
            c = hsv(hue + r.random() * 0.25, 0.5 + r.random() * 0.4, 0.6 + r.random() * 0.4)
            d.ellipse([cx - rr, cy - rr, cx + rr, cy + rr], fill=c + (70 + r.randint(0, 70),))
    elif kind == 2:  # a city at dusk
        x = 0
        while x < w:
            bw = r.randint(int(w * 0.04), int(w * 0.12))
            bh = int(h * (0.2 + r.random() * 0.4))
            col = lerp(sky_t, (3, 4, 10), 0.6 + r.random() * 0.3)
            d.rectangle([x, h - bh, x + bw, h], fill=col + (255,))
            for wy in range(h - bh + 8, h - 8, 14):
                for wx in range(x + 5, x + bw - 5, 11):
                    if r.random() < 0.35:
                        d.rectangle([wx, wy, wx + 4, wy + 6], fill=acc + (200,))
            x += bw + r.randint(0, 6)
    elif kind == 3:  # waves
        for i in range(9):
            base = int(h * (0.35 + i * 0.075))
            col = lerp(sky_b, (4, 10, 30), i / 9.0 * 0.85)
            pts = [(0, h)]
            ph, amp = r.random() * 6, h * (0.02 + 0.01 * i)
            for x in range(0, w + 8, 8):
                pts.append((x, base + math.sin(ph + x / (w * 0.12) + i) * amp))
            pts.append((w, h))
            d.polygon(pts, fill=col + (255,))
    elif kind == 4:  # a planet with a ring, over stars
        for _ in range(int(w * h / 1800)):
            x, y = r.randint(0, w), r.randint(0, h)
            a = r.randint(60, 230)
            d.point((x, y), fill=(255, 255, 255, a))
        pr = int(min(w, h) * 0.3)
        cx, cy = int(w * (0.35 + r.random() * 0.3)), int(h * 0.42)
        planet = gradient(pr * 2, pr * 2, hsv(hue + 0.1, 0.4, 1.0), hsv(hue, 0.7, 0.25))
        m = Image.new("L", (pr * 2, pr * 2), 0)
        ImageDraw.Draw(m).ellipse([0, 0, pr * 2 - 1, pr * 2 - 1], fill=255)
        d.ellipse([cx - int(pr * 1.7), cy - int(pr * 0.35), cx + int(pr * 1.7), cy + int(pr * 0.35)], outline=acc + (140,), width=max(2, pr // 12))
        img.paste(planet, (cx - pr, cy - pr), m)
        d = ImageDraw.Draw(img, "RGBA")
        d.arc([cx - int(pr * 1.7), cy - int(pr * 0.35), cx + int(pr * 1.7), cy + int(pr * 0.35)], 0, 180, fill=acc + (220,), width=max(2, pr // 12))
    else:  # shards
        for _ in range(12):
            pts = [(r.randint(-w // 4, w + w // 4), r.randint(-h // 4, h + h // 4)) for _ in range(3)]
            c = hsv(hue + r.random() * 0.2, 0.5 + r.random() * 0.3, 0.4 + r.random() * 0.6)
            d.polygon(pts, fill=c + (90 + r.randint(0, 80),))
    img = img.filter(ImageFilter.GaussianBlur(0.8))
    # film grain
    noise = Image.effect_noise((w, h), 18).convert("RGB")
    img = Image.blend(img, noise, 0.04)
    return img

def font(path, size):
    return ImageFont.truetype(path, size)

def fit_text(draw, text, path, width, start, lines_max):
    size = start
    while size > 14:
        f = font(path, size)
        words, lines, cur = text.split(), [], ""
        for wd in words:
            t = (cur + " " + wd).strip()
            if draw.textlength(t, font=f) <= width:
                cur = t
            else:
                if cur:
                    lines.append(cur)
                cur = wd
        lines.append(cur)
        if len(lines) <= lines_max and all(draw.textlength(l, font=f) <= width for l in lines):
            return f, lines
        size -= 2
    return font(path, 14), [text]

def poster(path, key, title, tag):
    w, h = 300, 450
    img = motif(w, h, key)
    ov = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    od = ImageDraw.Draw(ov)
    for y in range(int(h * 0.5), h):
        a = int(235 * ((y - h * 0.5) / (h * 0.5)) ** 1.4)
        od.line([(0, y), (w, y)], fill=(4, 6, 12, a))
    img = Image.alpha_composite(img.convert("RGBA"), ov)
    d = ImageDraw.Draw(img)
    f, lines = fit_text(d, title.upper(), FONT_B, w - 44, 44, 4)
    lh = int(f.size * 1.15)
    y = h - 28 - lh * len(lines) - 26
    d.text((24, y - 22), tag.upper(), font=font(FONT_R, 12), fill=(255, 255, 255, 190))
    for i, l in enumerate(lines):
        d.text((24 + 1, y + i * lh + 2), l, font=f, fill=(0, 0, 0, 140))
        d.text((24, y + i * lh), l, font=f, fill=(255, 255, 255, 255))
    img.convert("RGB").save(path, "JPEG", quality=82, optimize=True)

def backdrop(path, key):
    img = motif(960, 540, key + "|back")
    img.convert("RGB").save(path, "JPEG", quality=76, optimize=True)

def logo(path, name, cat):
    w = 192
    r = rng_for("logo", name)
    hue = (cat * 0.17 + r.random() * 0.08)
    img = gradient(w, w, hsv(hue, 0.65, 0.95), hsv(hue + 0.05, 0.8, 0.45)).convert("RGBA")
    m = Image.new("L", (w, w), 0)
    ImageDraw.Draw(m).rounded_rectangle([0, 0, w - 1, w - 1], radius=34, fill=255)
    out = Image.new("RGBA", (w, w), (0, 0, 0, 0))
    out.paste(img, (0, 0), m)
    d = ImageDraw.Draw(out)
    words = [x for x in name.replace("&", " ").split() if x]
    mono = (words[0][0] + (words[1][0] if len(words) > 1 else words[0][1])).upper()
    mono = {"Makers": "MK", "Matinee": "MT", "Pitchside": "PS", "Pebble TV": "PB", "Wildlands": "WL"}.get(name, mono)
    if len(words) > 1 and words[-1].isdigit():
        mono = words[0][0].upper() + words[-1]
    f = font(FONT_B, 78)
    tw = d.textlength(mono, font=f)
    d.text(((w - tw) / 2 + 2, 38 + 3), mono, font=f, fill=(0, 0, 0, 90))
    d.text(((w - tw) / 2, 38), mono, font=f, fill=(255, 255, 255, 255))
    f2, lines = fit_text(d, name, FONT_R, w - 24, 20, 1)
    tw2 = d.textlength(lines[0], font=f2)
    d.text(((w - tw2) / 2, 142), lines[0], font=f2, fill=(255, 255, 255, 230))
    out.save(path, "PNG", optimize=True)

# ---------------------------------------------------------------- the C++ tables
def q(s):
    return '"' + s.replace("\\", "\\\\").replace('"', '\\"') + '"'

def header():
    o = []
    o.append("// GENERATED by tools/make_demo.py: the made-up channels, programmes, films and shows of the demo (armchairiptv --demo). Do not edit.")
    o.append("#pragma once\nnamespace arm {\nnamespace demo {\n")
    o.append("struct Cat { int id; const char* name; };")
    o.append("struct Channel { int id; const char* name; int cat; };")
    o.append("struct Prog { const char* title; const char* desc; };")
    o.append("struct Film { int id; const char* name; int year; int cat; double rating; int mins; const char* genre; const char* director; const char* cast; const char* plot; };")
    o.append("struct Show { int id; const char* name; int year; int cat; double rating; int seasons; const char* genre; const char* cast; const char* plot; const char* hero; };\n")
    o.append("inline const Cat LIVE_CATS[] = {" + ", ".join("{%d, %s}" % (i, q(n)) for i, n in LIVE_CATS) + "};")
    o.append("inline const Cat FILM_CATS[] = {" + ", ".join("{%d, %s}" % (i, q(n)) for i, n in FILM_CATS) + "};")
    o.append("inline const Cat SHOW_CATS[] = {" + ", ".join("{%d, %s}" % (i, q(n)) for i, n in SHOW_CATS) + "};")
    o.append("inline const Channel CHANNELS[] = {\n    " + ",\n    ".join("{%d, %s, %d}" % (i + 1, q(n), c) for i, (n, c) in enumerate(CHANNELS)) + "};")
    for c in sorted(POOLS):
        o.append("inline const Prog POOL_%d[] = {\n    " % c + ",\n    ".join("{%s, %s}" % (q(t), q(d)) for t, d in POOLS[c]) + "};")
    o.append("inline const Prog* pool_of(int cat, int* n) {\n    switch (cat) {")
    for c in sorted(POOLS):
        o.append("        case %d: *n = %d; return POOL_%d;" % (c, len(POOLS[c]), c))
    o.append("        default: *n = 0; return nullptr;\n    }\n}")
    o.append("inline const Film FILMS[] = {\n    " + ",\n    ".join(
        "{%d, %s, %d, %d, %.1f, %d, %s, %s, %s, %s}" % (i + 1, q(f[0]), f[1], f[2], f[3], f[4], q(f[5]), q(f[6]), q(f[7]), q(f[8])) for i, f in enumerate(FILMS)) + "};")
    o.append("inline const Show SHOWS[] = {\n    " + ",\n    ".join(
        "{%d, %s, %d, %d, %.1f, %d, %s, %s, %s, %s}" % (i + 1, q(s[0]), s[1], s[2], s[3], s[4], q(s[5]), q(s[6]), q(s[7]), q(s[8])) for i, s in enumerate(SHOWS)) + "};")
    o.append("inline const char* const ADJ[] = {" + ", ".join(q(a) for a in ADJ) + "};")
    o.append("inline const char* const NOUN[] = {" + ", ".join(q(a) for a in NOUN) + "};")
    o.append("inline const char* const EP_PLOTS[] = {" + ", ".join(q(a) for a in EP_PLOTS) + "};")
    o.append("inline const char* const STREAMS[] = {" + ", ".join(q(a) for a in STREAMS) + "};")
    o.append("\n}  // namespace demo\n}  // namespace arm\n")
    return "\n".join(o)

def main():
    os.makedirs(ART, exist_ok=True)
    for i, (n, c) in enumerate(CHANNELS):
        logo(os.path.join(ART, "logo_%d.png" % (i + 1)), n, c)
    for i, f in enumerate(FILMS):
        poster(os.path.join(ART, "film_%d.jpg" % (i + 1)), "film%d" % i, f[0], f[5].split(",")[0] + " · " + str(f[1]))
        backdrop(os.path.join(ART, "film_%d_back.jpg" % (i + 1)), "film%d" % i)
    for i, s in enumerate(SHOWS):
        poster(os.path.join(ART, "show_%d.jpg" % (i + 1)), "show%d" % i, s[0], s[5].split(",")[0] + " · " + str(s[1]))
        backdrop(os.path.join(ART, "show_%d_back.jpg" % (i + 1)), "show%d" % i)
    with open(os.path.join(ROOT, "core", "demo_data.h"), "w") as fh:
        fh.write(header())
    print("done:", len(os.listdir(ART)), "pictures")

if __name__ == "__main__":
    main()
