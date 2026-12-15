"""
reallife/store.py — Persistenza e logica della Fase B di Huntix "Real Life".

Gestisce (tutto lato backend, DB Postgres condiviso):
  • world_state vivo: data/ora/stagione/meteo che avanzano nel tempo reale
  • bisogni stile Sims (fame/sonno/igiene/socialità/divertimento) con decay
    temporale e ricarica interagendo (chat) con i personaggi
  • skill dell'utente che sbloccano dialoghi/attività speciali con certi NPC
  • mappa/città 2D: posizioni dei personaggi su una griglia
"""
import logging
import random
from datetime import datetime, date, time, timedelta
from db import get_conn, put_conn

logger = logging.getLogger(__name__)

# Velocità del tempo di gioco: 1 secondo reale = N minuti di gioco.
# Con 6 -> un giorno di gioco passa ogni 4 minuti reali (città "viva").
GAME_MIN_PER_REAL_SEC = 6

SEASONS = ["Primavera", "Estate", "Autunno", "Inverno"]
WEATHERS = ["Soleggiato", "Nuvoloso", "Pioggia", "Neve", "Nebbia", " Temporale".strip()]

# Tasso di decay dei bisogni per ora reale (punti/ore). Clamp 0..100.
NEED_DECAY_PER_HOUR = {
    "hunger": 8.0,
    "sleep": 6.0,
    "hygiene": 4.0,
    "social": 5.0,
    "fun": 5.0,
    "thirst": 8.0,
}
NEED_START = 60.0
PLAYER_CHARACTER_ID = "player"

# Catalogo skill: ogni skill sblocca dialoghi/attività speciali con i personaggi
# i cui tag contengono `tag`. L'XP cresce interagendo con NPC affini.
SKILL_CATALOG = {
    "umorismo": {"name": "Umorismo", "desc": "Sblocca battute e prendere in giro affettuoso.", "tag": "Umorismo"},
    "empatia":  {"name": "Empatia", "desc": "Sblocca confidenze profonde e supporto.", "tag": "Lealtà"},
    "gaming":   {"name": "Gaming", "desc": "Sblocca sessioni di gioco e trash talk.", "tag": "Gaming"},
    "cucina":   {"name": "Cucina", "desc": "Sblocca ricette e pranzi insieme.", "tag": "Cucina"},
    "musica":   {"name": "Musica", "desc": "Sblocca concerti e playlist condivise.", "tag": "Musica"},
    "intelligenza": {"name": "Intelligenza", "desc": "Sblocca dibattiti e puzzle.", "tag": "Intelligenza"},
    "business": {"name": "Business", "desc": "Sblocca attività e incarichi commerciali.", "tag": "Business"},
    "medicina": {"name": "Medicina", "desc": "Sblocca attività e incarichi sanitari.", "tag": "Medicina"},
    "sport": {"name": "Sport", "desc": "Sblocca allenamenti e attività sportive.", "tag": "Sport"},
    "quotidiano": {"name": "Quotidiano", "desc": "Sblocca attività di vita quotidiana.", "tag": "Quotidiano"},
    "storia": {"name": "Storia", "desc": "Sblocca racconti e attività culturali.", "tag": "Storia"},
    "creativi": {"name": "Creatività", "desc": "Sblocca attività artistiche e creative.", "tag": "Creatività"},
}
SKILL_XP_PER_LEVEL = 100


def init_reallife_tables():
    conn = get_conn()
    try:
        cur = conn.cursor()
        cur.execute("""
            CREATE TABLE IF NOT EXISTS reallife_world (
                id INTEGER PRIMARY KEY DEFAULT 1,
                game_date DATE NOT NULL,
                game_time TIME NOT NULL,
                season TEXT NOT NULL,
                weather TEXT NOT NULL,
                updated_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP
            )
        """)
        cur.execute("""
            INSERT INTO reallife_world (id, game_date, game_time, season, weather)
            VALUES (1, %s, %s, %s, %s)
            ON CONFLICT (id) DO NOTHING
        """, (date(2025, 1, 1), time(8, 0), "Inverno", "Soleggiato"))

        cur.execute("""
            CREATE TABLE IF NOT EXISTS reallife_needs (
                user_id TEXT NOT NULL,
                character_id TEXT NOT NULL,
                hunger REAL DEFAULT 60,
                sleep REAL DEFAULT 60,
                hygiene REAL DEFAULT 60,
                social REAL DEFAULT 60,
                fun REAL DEFAULT 60,
                thirst REAL DEFAULT 60,
                last_update TIMESTAMP DEFAULT CURRENT_TIMESTAMP,
                PRIMARY KEY (user_id, character_id)
            )
        """)
        cur.execute(
            "ALTER TABLE reallife_needs ADD COLUMN IF NOT EXISTS thirst REAL DEFAULT 60"
        )
        for column in ("hunger", "sleep", "hygiene", "social", "fun", "thirst"):
            cur.execute(
                f"ALTER TABLE reallife_needs ALTER COLUMN {column} SET DEFAULT 60"
            )
        cur.execute("""
            CREATE TABLE IF NOT EXISTS reallife_skills (
                user_id TEXT NOT NULL,
                skill_id TEXT NOT NULL,
                level INTEGER DEFAULT 1,
                xp INTEGER DEFAULT 0,
                PRIMARY KEY (user_id, skill_id)
            )
        """)
        cur.execute("""
            CREATE TABLE IF NOT EXISTS reallife_need_actions (
                user_id TEXT NOT NULL,
                action_id TEXT NOT NULL,
                PRIMARY KEY (user_id, action_id)
            )
        """)
        cur.execute("""
            CREATE TABLE IF NOT EXISTS reallife_map (
                character_id TEXT PRIMARY KEY,
                x REAL NOT NULL,
                y REAL NOT NULL,
                zone TEXT DEFAULT ''
            )
        """)
        conn.commit()
    finally:
        put_conn(conn)


# ── World State ──────────────────────────────────────────────────────────────
def _season_for_month(month: int) -> str:
    if 3 <= month <= 5:
        return "Primavera"
    if 6 <= month <= 8:
        return "Estate"
    if 9 <= month <= 11:
        return "Autunno"
    return "Inverno"


def get_world_state() -> dict:
    """Ritorna lo stato del mondo avanzando il tempo in base al reale trascorso."""
    conn = get_conn()
    try:
        cur = conn.cursor()
        cur.execute("SELECT game_date, game_time, season, weather, updated_at FROM reallife_world WHERE id=1")
        row = cur.fetchone()
        if not row:
            init_reallife_tables()
            cur.execute("SELECT game_date, game_time, season, weather, updated_at FROM reallife_world WHERE id=1")
            row = cur.fetchone()

        gdate = row["game_date"]
        gtime = row["game_time"]
        season = row["season"]
        weather = row["weather"]
        last = row["updated_at"] or datetime.now()

        now = datetime.now()
        elapsed_sec = max(0.0, (now - last).total_seconds())
        add_min = int(elapsed_sec * GAME_MIN_PER_REAL_SEC)

        if add_min > 0:
            base_dt = datetime.combine(gdate, gtime)
            new_dt = base_dt + timedelta(minutes=add_min)
            new_date = new_dt.date()
            new_time = new_dt.time()
            rolled_day = new_date != gdate
            new_season = _season_for_month(new_dt.month)
            if rolled_day:
                weather = random.choice(WEATHERS)
                season = new_season
            elif new_season != season:
                season = new_season
            cur.execute(
                "UPDATE reallife_world SET game_date=%s, game_time=%s, season=%s, weather=%s, updated_at=%s WHERE id=1",
                (new_date, new_time, season, weather, now),
            )
            conn.commit()
            gdate, gtime, season, weather = new_date, new_time, season, weather

        return {
            "date": gdate.isoformat(),
            "time": gtime.strftime("%H:%M"),
            "season": season,
            "weather": weather,
        }
    finally:
        put_conn(conn)


# ── Needs (Sims) ─────────────────────────────────────────────────────────────
def _decay_needs(hunger, sleep, hygiene, social, fun, thirst, last: datetime) -> tuple:
    now = datetime.now()
    if last.tzinfo is not None:
        now = now.replace(tzinfo=last.tzinfo)
    hours = (now - last).total_seconds() / 3600.0
    if hours <= 0:
        return hunger, sleep, hygiene, social, fun, thirst
    out = []
    for val, key in zip((hunger, sleep, hygiene, social, fun, thirst),
                        ("hunger", "sleep", "hygiene", "social", "fun", "thirst")):
        val = val - NEED_DECAY_PER_HOUR[key] * hours
        out.append(max(0.0, min(100.0, val)))
    return tuple(out)


def get_needs(user_id: str, character_id: str) -> dict:
    conn = get_conn()
    try:
        cur = conn.cursor()
        cur.execute(
            "SELECT hunger, sleep, hygiene, social, fun, thirst, last_update "
            "FROM reallife_needs WHERE user_id=%s AND character_id=%s",
            (user_id, character_id),
        )
        row = cur.fetchone()
        is_new = row is None
        if is_new:
            cur.execute(
                "INSERT INTO reallife_needs (user_id, character_id) VALUES (%s, %s) "
                "ON CONFLICT (user_id, character_id) DO NOTHING RETURNING user_id",
                (user_id, character_id),
            )
            is_new = cur.fetchone() is not None
            cur.execute(
                "SELECT hunger, sleep, hygiene, social, fun, thirst, last_update "
                "FROM reallife_needs WHERE user_id=%s AND character_id=%s FOR UPDATE",
                (user_id, character_id),
            )
            row = cur.fetchone()
        hunger, sleep, hygiene, social, fun, thirst, last = (
            row["hunger"], row["sleep"], row["hygiene"], row["social"],
            row["fun"], row["thirst"], row["last_update"],
        )
        hunger, sleep, hygiene, social, fun, thirst = _decay_needs(
            hunger, sleep, hygiene, social, fun, thirst, last
        )
        cur.execute(
            "UPDATE reallife_needs SET hunger=%s, sleep=%s, hygiene=%s, social=%s, "
            "fun=%s, thirst=%s, last_update=%s "
            "WHERE user_id=%s AND character_id=%s",
            (hunger, sleep, hygiene, social, fun, thirst, datetime.now(), user_id, character_id),
        )
        conn.commit()
        return {"user_id": user_id, "character_id": character_id,
                "hunger": round(hunger, 1), "sleep": round(sleep, 1), "hygiene": round(hygiene, 1),
                "social": round(social, 1), "fun": round(fun, 1), "thirst": round(thirst, 1),
                "is_new": is_new}
    finally:
        put_conn(conn)


def apply_needs_gain_in_transaction(cur, user_id: str, character_id: str, gains: dict) -> dict:
    """Apply need gains through a cursor owned by the caller's transaction."""
    cur.execute(
        "INSERT INTO reallife_needs (user_id, character_id) VALUES (%s, %s) "
        "ON CONFLICT (user_id, character_id) DO NOTHING",
        (user_id, character_id),
    )
    cur.execute(
        "SELECT hunger, sleep, hygiene, social, fun, thirst, last_update "
        "FROM reallife_needs WHERE user_id=%s AND character_id=%s FOR UPDATE",
        (user_id, character_id),
    )
    row = cur.fetchone()
    values = dict(zip(
        ("hunger", "sleep", "hygiene", "social", "fun", "thirst"),
        _decay_needs(
            row["hunger"], row["sleep"], row["hygiene"], row["social"],
            row["fun"], row["thirst"], row["last_update"],
        ),
    ))
    for key, gain in gains.items():
        if key in values:
            values[key] = max(0.0, min(100.0, values[key] + float(gain)))
    cur.execute(
        "UPDATE reallife_needs SET hunger=%s, sleep=%s, hygiene=%s, social=%s, "
        "fun=%s, thirst=%s, last_update=%s WHERE user_id=%s AND character_id=%s",
        (
            values["hunger"], values["sleep"], values["hygiene"],
            values["social"], values["fun"], values["thirst"], datetime.now(),
            user_id, character_id,
        ),
    )
    return {
        "user_id": user_id, "character_id": character_id,
        **{key: round(value, 1) for key, value in values.items()},
    }


def apply_needs_gain(user_id: str, character_id: str, gains: dict) -> dict:
    """Applica gain ai bisogni, dopo il decay, con valori limitati a 0..100."""
    conn = get_conn()
    try:
        needs = apply_needs_gain_in_transaction(conn.cursor(), user_id, character_id, gains)
        conn.commit()
        return needs
    finally:
        put_conn(conn)


def apply_player_need_action(user_id: str, action_id: str, need_key: str, gain: float) -> dict:
    """Apply one queued client action exactly once."""
    conn = get_conn()
    try:
        cur = conn.cursor()
        cur.execute(
            "INSERT INTO reallife_need_actions (user_id, action_id) "
            "VALUES (%s, %s) ON CONFLICT (user_id, action_id) DO NOTHING "
            "RETURNING action_id",
            (user_id, action_id),
        )
        if not cur.fetchone():
            conn.rollback()
            return get_needs(user_id, PLAYER_CHARACTER_ID)
        needs = apply_needs_gain_in_transaction(
            cur, user_id, PLAYER_CHARACTER_ID, {need_key: gain}
        )
        conn.commit()
        return needs
    finally:
        put_conn(conn)


def recharge_needs(user_id: str, character_id: str, interaction: str = "chat") -> dict:
    """Ricarica i bisogni interagendo (parlare fa salire social/fun, un po' gli altri)."""
    gains = {
        "social": 15.0, "fun": 12.0, "hygiene": 3.0,
        "sleep": 2.0, "hunger": 5.0, "thirst": 3.0,
    }
    if interaction == "activity":
        gains = {k: v * 1.6 for k, v in gains.items()}
    return apply_needs_gain(user_id, character_id, gains)


# ── Skills ─────────────────────────────────────────────────────────────────
def get_skills(user_id: str) -> dict:
    conn = get_conn()
    try:
        cur = conn.cursor()
        cur.execute("SELECT skill_id, level, xp FROM reallife_skills WHERE user_id=%s", (user_id,))
        rows = cur.fetchall()
        owned = {r["skill_id"]: {"level": r["level"], "xp": r["xp"]} for r in rows}
        cur.execute("SELECT skill_id, level FROM user_skills WHERE user_id=%s", (user_id,))
        legacy = {
            row["skill_id"]: max(0, row["level"])
            for row in cur.fetchall()
            if row["skill_id"] in SKILL_CATALOG
        }
        catalog = []
        for sid, meta in SKILL_CATALOG.items():
            progress = legacy.get(sid, 0)
            o = owned.get(
                sid,
                {
                    "level": progress // SKILL_XP_PER_LEVEL,
                    "xp": progress % SKILL_XP_PER_LEVEL,
                },
            )
            catalog.append({
                "id": sid, "name": meta["name"], "desc": meta["desc"],
                "tag": meta["tag"], "level": o["level"], "xp": o["xp"],
                "unlocked": o["level"] > 0,
            })
        return {"user_id": user_id, "skills": catalog}
    finally:
        put_conn(conn)


def get_skill_progress(user_id: str, skill_id: str) -> dict:
    """Returns the shared skill level/XP, importing legacy work progress if needed."""
    conn = get_conn()
    try:
        cur = conn.cursor()
        cur.execute(
            "SELECT level, xp FROM reallife_skills WHERE user_id=%s AND skill_id=%s",
            (user_id, skill_id),
        )
        row = cur.fetchone()
        if row:
            return {"level": row["level"], "xp": row["xp"]}

        # Older work progression stored earned points in user_skills.level.
        cur.execute(
            "SELECT level FROM user_skills WHERE user_id=%s AND skill_id=%s",
            (user_id, skill_id),
        )
        legacy = cur.fetchone()
        progress = max(0, legacy["level"]) if legacy else 0
        return {"level": progress // SKILL_XP_PER_LEVEL, "xp": progress % SKILL_XP_PER_LEVEL}
    finally:
        put_conn(conn)


def add_skill_xp_in_transaction(cur, user_id: str, character_tags: list, amount: int = 20) -> list:
    """Apply XP using the caller's transaction."""
    leveled_up = []
    tags = set(t.lower() for t in (character_tags or []))
    matched = [sid for sid, meta in SKILL_CATALOG.items() if meta["tag"].lower() in tags]
    if not matched:
        matched = ["intelligenza"]
    for sid in matched:
        cur.execute(
            "INSERT INTO reallife_skills (user_id, skill_id, level, xp) "
            "VALUES (%s, %s, 0, 0) ON CONFLICT (user_id, skill_id) "
            "DO NOTHING RETURNING skill_id",
            (user_id, sid),
        )
        created = cur.fetchone() is not None
        cur.execute(
            "SELECT level, xp FROM reallife_skills "
            "WHERE user_id=%s AND skill_id=%s FOR UPDATE",
            (user_id, sid),
        )
        row = cur.fetchone()
        level, xp = row["level"], row["xp"]
        if created:
            cur.execute(
                "SELECT level FROM user_skills WHERE user_id=%s AND skill_id=%s",
                (user_id, sid),
            )
            legacy = cur.fetchone()
            legacy_progress = max(0, legacy["level"]) if legacy else 0
            level, xp = divmod(legacy_progress, SKILL_XP_PER_LEVEL)
        xp += amount
        while xp >= SKILL_XP_PER_LEVEL:
            xp -= SKILL_XP_PER_LEVEL
            level += 1
            leveled_up.append(sid)
        cur.execute(
            "INSERT INTO reallife_skills (user_id, skill_id, level, xp) VALUES (%s, %s, %s, %s) "
            "ON CONFLICT (user_id, skill_id) DO UPDATE SET level=%s, xp=%s",
            (user_id, sid, level, xp, level, xp),
        )
    return leveled_up


def add_skill_xp(user_id: str, character_tags: list, amount: int = 20) -> list:
    """Aggiunge XP alle skill del personaggio e restituisce quelle salite di livello."""
    conn = get_conn()
    try:
        leveled_up = add_skill_xp_in_transaction(
            conn.cursor(), user_id, character_tags, amount
        )
        conn.commit()
        return leveled_up
    finally:
        put_conn(conn)


# ── Map (città 2D) ────────────────────────────────────────────────────────
def _seed_map():
    """Assegna posizioni deterministiche ai personaggi su una griglia 100x100."""
    from characters import list_characters
    chars = list_characters()
    if not chars:
        return
    conn = get_conn()
    try:
        cur = conn.cursor()
        cats = []
        for c in chars:
            cat = (c.get("category") or "altro")
            if cat not in cats:
                cats.append(cat)
        n = max(1, len(cats))
        for c in chars:
            cid = c.get("id")
            cat = c.get("category") or "altro"
            zone_idx = cats.index(cat)
            # zona = fascia verticale; posizione pseudo-casuale ma stabile (hash id)
            h = abs(hash(cid)) % 10000
            x = 8 + (h % 84)
            y = 8 + (((zone_idx + 1) * (h % 84)) % 84)
            cur.execute(
                "INSERT INTO reallife_map (character_id, x, y, zone) VALUES (%s, %s, %s, %s) "
                "ON CONFLICT (character_id) DO NOTHING",
                (cid, x, y, cat),
            )
        conn.commit()
    finally:
        put_conn(conn)


def get_map_state() -> dict:
    conn = get_conn()
    try:
        cur = conn.cursor()
        cur.execute("SELECT COUNT(*) AS n FROM reallife_map")
        if (cur.fetchone() or {}).get("n", 0) == 0:
            _seed_map()
        cur.execute("SELECT character_id, x, y, zone FROM reallife_map")
        rows = cur.fetchall()
        from characters import get_character
        nodes = []
        for r in rows:
            ch = get_character(r["character_id"]) or {}
            nodes.append({
                "id": r["character_id"], "x": float(r["x"]), "y": float(r["y"]),
                "zone": r["zone"],
                "name": ch.get("name", r["character_id"]),
                "avatar": ch.get("avatar", "🙂"),
                "category": ch.get("category", r["zone"]),
            })
        return {"width": 100, "height": 100, "nodes": nodes}
    finally:
        put_conn(conn)
