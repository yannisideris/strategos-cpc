"""Card data for Strategos CPC.

data/cards.csv is the source of truth. The first run creates it from CARD_DATA in the original
Tkinter prototype (source/*.pyw); after that it is edited by hand (short names, ability codes).
This script turns it into src/cards.c / src/cards.h for the logic bank.
"""
import csv, json, re, sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CSV = ROOT / "data" / "cards.csv"
PROTO = ROOT / "source" / "strategos_tarot_duel_v2_fixed_launchsafe_scrollfix.pyw"
GROUPS = ["Hero", "Military Unit", "Mythological Beast", "Spellcaster", "Building/Settlement", "Deity's Favor"]
BANDS = ["6-10", "11-15", "16-18", "19-20"]
FIELDS = ["id", "group", "band", "name", "short", "str", "hp", "uses", "ability"]
SHORT = 9

def ascii_up(s):
    s = s.replace("\u2019", "'").replace("\u2018", "'").replace("\u2013", "-").replace("\u2014", "-")
    s = s.encode("ascii", "ignore").decode()
    return s.upper()

DROP = {"THE", "OF", "A", "AN", "AND", "FAVOR", "CASTER", "GREAT", "WISE", "STRONG"}
def guess_short(name):
    """First guess only: the hand-edited CSV wins."""
    n = ascii_up(name)
    n = re.sub(r"\(.*?\)", "", n)
    words = [w.strip(",.'") for w in re.split(r"[\s\-]+", n) if w.strip(",.'")]
    if n.startswith("FAVOR OF "):
        words = words[2:]
    key = [w for w in words if w not in DROP] or words
    for w in key:
        if len(w) <= SHORT and len(w) >= 4:
            return w
    return key[0][:SHORT]

def clean_name(name):
    n = re.sub(r"\s*\(.*?\)", "", ascii_up(name)).strip()
    return n

def create_csv():
    s = PROTO.read_text(encoding="utf-8")
    data = json.loads(re.search(r'CARD_DATA = json.loads\(r"""(.*?)"""\)', s, re.S).group(1))
    data.sort(key=lambda c: (GROUPS.index(c["group"]), BANDS.index(c["band"])))
    CSV.parent.mkdir(exist_ok=True)
    with CSV.open("w", newline="", encoding="utf-8") as f:
        w = csv.DictWriter(f, FIELDS)
        w.writeheader()
        for i, c in enumerate(data):
            w.writerow({"id": i, "group": c["group"], "band": c["band"], "name": clean_name(c["name"]),
                        "short": guess_short(c["name"]), "str": c.get("strength") or 0,
                        "hp": c.get("hit_points") or 0, "uses": c.get("uses") or 0,
                        "ability": c["ability"]})
    print(f"created {CSV.relative_to(ROOT)} ({len(data)} cards)")

def load():
    with CSV.open(encoding="utf-8") as f:
        return list(csv.DictReader(f))

# ------------------------------------------------------------------ rules data
TRAITS = "RFCGAHPT2WLBSKXM"          # bit k = letter k
TRAIT_TEXT = {"R": "ARCHER", "F": "FLIES", "C": "CHARGES", "G": "GUARDS", "A": "ARMORED", "H": "REGENERATES",
              "P": "VENOMOUS", "T": "TRAMPLES", "2": "STRIKES TWICE", "W": "SHOOTS EACH TURN",
              "L": "LEADS: ALLIES +1", "B": "BANE OF BEASTS", "S": "BREAKS WALLS", "K": "GROWS BY KILLING",
              "X": "RISES ONCE", "M": "MENDS AN ALLY EACH TURN"}
EFFECTS = ["", "dmg", "all", "multi", "heal", "healall", "str", "hp", "weak", "weakall", "stun", "stunall", "extra",
           "draw", "summon", "shield", "shieldall", "convert", "slay", "slayhero", "revive", "drain", "skip", "steal",
           "venom", "cull", "lore"]
# summoned units: name, strength, hp, traits
TOKENS = [("WOLVES", 4, 5, "C"), ("CLAYGOLEM", 5, 8, "A"), ("ELEMENTAL", 6, 8, ""), ("DEMONS", 5, 6, "P"),
          ("GUARDIAN", 5, 7, "G"), ("FLEET", 7, 9, "R"), ("DRAGON", 8, 10, "F"), ("HOST", 6, 7, "C")]

def eff_text(e, n):
    n = int(n)
    pl = "S" if n != 1 else ""
    return {"dmg": f"{n} DAMAGE TO A FOE", "all": f"{n} DAMAGE TO ALL FOES", "multi": f"{n} DAMAGE TO 3 FOES",
            "heal": f"HEALS AN ALLY {n}", "healall": f"HEALS ALLIES {n}", "str": f"ALLIES +{n} STRENGTH",
            "hp": f"ALLIES +{n} HP", "weak": f"A FOE -{n} STRENGTH", "weakall": f"FOES -{n} STRENGTH",
            "stun": f"STUNS A FOE{' ' + str(n) + ' TURNS' if n > 1 else ''}", "stunall": "STUNS ALL FOES",
            "extra": "ONE MORE ACTION", "draw": f"DRAWS {n} CARD{pl}", "summon": f"CALLS {TOKENS[n][0]}",
            "shield": f"SHIELDS AN ALLY {n}", "shieldall": f"SHIELDS ALL ALLIES {n}", "convert": "WINS A FOE OVER",
            "slay": "DESTROYS A FOE", "slayhero": "DESTROYS A HERO", "revive": "RAISES THE FALLEN",
            "drain": f"DRAINS {n} HP", "skip": "FOE LOSES A TURN", "steal": "STEALS A CARD",
            "venom": "POISONS A FOE", "cull": f"SLAYS FOES WITH {n} HP OR LESS",
            "lore": f"ALLY CASTERS +{n} SPELL{pl}"}[e]

def describe(c):
    g = c["group"]
    effs = [eff_text(c[f"e{k}"], c[f"n{k}"]) for k in (1, 2) if c[f"e{k}"]]
    if c["e1"] == "slay" and c["e2"] == "slay":
        effs = ["DESTROYS TWO FOES"]
    if c["e1"] == "revive" and c["e2"] == "revive":
        effs = ["RAISES TWO OF THE FALLEN"]
    tr = [TRAIT_TEXT[t] for t in c["traits"]]
    e = ", ".join(effs)
    if g == "Spellcaster":
        n = int(c["uses"])
        parts = [f"CASTS {'ONCE' if n == 1 else 'TWICE' if n == 2 else str(n) + ' TIMES'}: {e}"]
    elif g == "Deity's Favor":
        parts = [e]
    else:
        parts = tr + ([("ENTERS: " if not tr else "") + e] if e else [])
        if not parts:
            parts = ["NO SPECIAL GIFT" if g != "Building/Settlement" else "A STRONG WALL"]
    t = ". ".join(parts)
    if len(t) > 40 and g not in ("Spellcaster", "Deity's Favor") and e:
        t = ". ".join(tr + [e])
    if len(t) > 40:
        t = t.replace('CASTS ONCE: ', 'ONCE: ')
    assert len(t) <= 40, (c["name"], t, len(t))
    return t

# peoples: a unit fights harder beside a hero of its own people, a hero on the ground of its own city
FOLK = ["", "GREEK", "PERSIAN", "INDIAN", "ROMAN", "EGYPTIAN", "CARTHAGE", "NORSE", "MESOPOTAMIA", "STEPPE",
        "TRIBES", "LEVANT"]
# old enemies (card ids, either way round): they fight each other harder
RIVALS = [(10, 12), (10, 51), (63, 12), (69, 12),             # Thermopylae
          (20, 2), (20, 28), (38, 2), (38, 28), (52, 2), (52, 28),   # Alexander against Darius and Porus
          (29, 25), (27, 55), (25, 55),                       # Rome and her enemies
          (13, 35), (13, 16), (23, 101), (39, 92), (112, 92), # the Mahabharata, the Ramayana, Kaliya, Garuda
          (7, 22), (18, 55), (18, 76), (8, 55), (8, 76),      # Tomyris, Spartacus, Boudica
          (24, 89), (30, 89), (31, 94), (11, 99), (11, 84), (11, 103), (11, 79),   # Greek heroes and their monsters
          (36, 118), (37, 107), (21, 78), (15, 90)]

def cstr(s):
    return '"' + s.replace("\\", "\\\\").replace('"', '\\"') + '"'

def emit(cards):
    for c in cards:
        assert len(c["short"]) <= SHORT and c["short"] == c["short"].upper(), c
        assert len(c["name"]) <= 40, c["name"]
    cards = cards + [{"group": "Military Unit", "band": "6-10", "name": t[0], "short": t[0], "str": t[1], "hp": t[2],
                      "uses": 0, "traits": t[3], "e1": "", "n1": 0, "e2": "", "n2": 0, "token": 1} for t in TOKENS]
    n = len(cards)
    # band index (0..3) in bits 0-1, group (0..5) in bits 2-4
    gb = [GROUPS.index(c["group"]) << 2 | BANDS.index(c["band"]) | (0x80 if c.get("token") else 0) for c in cards]
    tb = [sum(1 << TRAITS.index(t) for t in c["traits"]) for c in cards]
    first = []                       # first card of each (group, band) and the count
    for g in range(6):
        for b in range(4):
            ids = [i for i, c in enumerate(cards) if gb[i] == (g << 2 | b)]
            first.append((ids[0], len(ids)) if ids else (0, 0))
    out = ["/* generated by tools/cards.py from data/cards.csv: do not edit */", '#include "common.h"',
           '#include "cards.h"']
    out.append(f"const u8 card_gb[NCARDS] = {{{', '.join(map(str, gb))}}};")
    out.append(f"const u8 card_str[NCARDS] = {{{', '.join(str(c['str']) for c in cards)}}};")
    out.append(f"const u8 card_hp[NCARDS] = {{{', '.join(str(c['hp']) for c in cards)}}};")
    out.append(f"const u8 card_uses[NCARDS] = {{{', '.join(str(c['uses']) for c in cards)}}};")
    out.append(f"const u8 card_folk[NCARDS] = {{{', '.join(str(FOLK.index(c.get('folk') or '')) for c in cards)}}};")
    out.append(f"const u8 rivals[NRIVALS][2] = {{{', '.join('{%d,%d}' % r for r in RIVALS)}}};")
    out.append(f"const u16 card_traits[NCARDS] = {{{', '.join(map(str, tb))}}};")
    out.append(f"const u8 card_e[NCARDS][4] = {{{', '.join('{%d,%s,%d,%s}' % (EFFECTS.index(c['e1']), c['n1'] or 0, EFFECTS.index(c['e2']), c['n2'] or 0) for c in cards)}}};")
    out.append("const char *const card_desc[NCARDS] = {" + ", ".join(cstr(describe(c) if not c.get("token") else "SUMMONED") for c in cards) + "};")
    out.append(f"const u8 band_first[24] = {{{', '.join(str(a) for a, _ in first)}}};")
    out.append(f"const u8 band_count[24] = {{{', '.join(str(b) for _, b in first)}}};")
    names = ("const char card_short[NCARDS][10] = {" + ", ".join(cstr(c["short"]) for c in cards) + "};")
    names += "\nconst char *const card_name[NCARDS] = {" + ", ".join(cstr(c["name"]) for c in cards) + "};"
    (ROOT / "src" / "names.c").write_text('/* generated by tools/cards.py: the names on the cards, kept in the shared bank */\n#include "common.h"\n#include "cards.h"\n' + names + "\n")
    (ROOT / "src" / "cards.c").write_text("\n".join(out) + "\n")
    h = ["/* generated by tools/cards.py: do not edit */", "#ifndef CARDS_H", "#define CARDS_H",
         f"#define NCARDS {n}", f"#define NRIVALS {len(RIVALS)}", f"#define NREAL {n - len(TOKENS)}", f"#define TOKEN0 {n - len(TOKENS)}",
         "".join(f"#define TR_{'TWICE' if t == '2' else t} {1 << k}\n" for k, t in enumerate(TRAITS)),
         "enum { " + ", ".join("E_" + (e.upper() or "NONE") for e in EFFECTS) + " };",
         "enum { G_HERO, G_UNIT, G_BEAST, G_MAGE, G_BUILD, G_FAVOR };",
         "#define CARD_GROUP(id) ((card_gb[id] >> 2) & 7)", "#define CARD_BAND(id) (card_gb[id] & 3)",
         "extern const u8 card_gb[NCARDS], card_str[NCARDS], card_hp[NCARDS], card_uses[NCARDS];",
         "extern const u8 band_first[24], band_count[24];",
         "extern const u16 card_traits[NCARDS];", "extern const u8 card_folk[NCARDS], rivals[NRIVALS][2];", "extern const u8 card_e[NCARDS][4];",
         "extern const char *const card_desc[NCARDS];",
         "extern const char card_short[NCARDS][10];", "extern const char *const card_name[NCARDS];", "#endif"]
    (ROOT / "src" / "cards.h").write_text("\n".join(h) + "\n")
    print(f"cards: {n}")

if __name__ == "__main__":
    if not CSV.exists():
        create_csv()
    emit(load())
