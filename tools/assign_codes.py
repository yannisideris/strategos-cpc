"""One-off: give every card in data/cards.csv its traits and effects (then the CSV is edited by hand).
Notation per card: 'traits|effect n|effect n'. Traits: R archer, F flies, C charge, G guard, A armor,
H regenerates, P venomous, T tramples, 2 strikes twice, W tower (WW two shots), L leader, B bane of beasts,
S breaks walls, K grows with kills, X rises once, M heals allies each turn."""
import csv
from pathlib import Path
ROOT = Path(__file__).resolve().parent.parent
A = """
L|  |weak 2|  |extra|  |shieldall|  |heal 3|  |stun 1|  |str 1|  C|str 1|  L|  |extra
G|shieldall  2|  L|  R|  R|  C|  A|  |shieldall|  |all 1|  |extra
KL|  AC|  |convert|  L|  B|  C|  |convert|  K|  T|  |weakall 1
BA|  F|stun 2|  F|weak 3|  |skip|  |revive|  AR|  T|dmg 3|  KA|  |summon 7|  |healall 4
G|  R|  |  R|  C|  R|  C|  C|  R|  G
C|  A|  G|  C|  F|  G|  |stun 1|  R|  R
CA|  S|  T|  CA|  GA|  RS|  TC|  G|  C|  A
GA|  TC|  AG|  CT|  FX|  R|all 2|  GA|  A|shieldall|  GT|  CF
P|  |multi 1|  |stun 1|  F|  |weak 1|  H|  P|weak 1|  |dmg 3|  |weakall 1|  P|dmg 2
C|  F|steal 1|  P|weak 2|  P|  |drain 2|  |stun 2|  |weak 2|  |dmg 3|  C|  2
H2|  F|dmg 3|  |summon 3|  FM|  AG|  |dmg 2|stun 1|  |all 3|  |weakall 1|  P|dmg 3|  FC
|multi 3|  FX|  |dmg 5|stun 1|  F|dmg 4|  TA|  KC|  |stunall 1|  F|multi 4|  |all 2|weakall 1|  P|all 2
|weakall 1|  |heal 3|  |weakall 1|  |shieldall|  |stun 1|  |weak 2|  |venom 3|  |summon 0
|dmg 4|  |shield 1|  |stun 1|  |shield 1|  |dmg 3|  |summon 1|  |multi 2|  |all 2|  |str 1|  |multi 3
|dmg 5|  |summon 2|  |multi 3|  |slay 1|  |stun 2|  |all 3|  |shieldall|  |stun 2|  |dmg 5|  |multi 4
|multi 4|  |revive|  |all 3|  |dmg 7|  |stunall 1|  |weakall 2|  |cull 4|  |summon 6|  |healall 5|  |shieldall
W|  M|  M|  L|  |draw 1|  |hp 2|  |draw 1|  W|  G|hp 2|  |draw 2
|shieldall|  |weakall 1|  |str 1|  |summon 4|  L|  G|summon 4|  G|shieldall|  WW|  GA|  |str 1|healall 2
GW|  |draw 2|  |draw 2|hp 1|  |skip|  L|str 1|  |extra|  GA|shieldall|  WWA|  LG|  |draw 3
M|healall 3|  |skip|  |stunall 1|draw 1|  |weakall 2|  |str 2|hp 2|  GAM|  W|summon 5
|extra|  |hp 1|draw 1|  |shieldall|  |healall 3|  |hp 2|  |weakall 1|  |draw 2|  |healall 2|  |dmg 3|  |draw 1|extra
|draw 2|hp 1|  |dmg 4|  |weakall 2|  |str 1|extra|  |multi 2|  |str 1|extra|  |shieldall|healall 1|  |str 2|  |all 2|  |all 1|weakall 1
|dmg 5|str 1|  |multi 3|  |summon 2|  |str 2|extra|  |all 3|  |str 2|hp 2|  |revive|hp 1|  |all 3|str 1|  |stunall 1|weakall 1|  |str 2|hp 3
|str 3|hp 3|  |str 2|extra|  |slay 1|slay 1|  |revive|revive|  |draw 3|  |shieldall|healall 3|  |str 2|weakall 2|  |slayhero|skip|  |all 3|healall 2|  |all 3|stunall 1
"""
specs = [s.strip() for s in A.replace("\n", "  ").split("  ") if s.strip() != ""]
# empty trait+effect entries ('|' alone or blank) are written as '|'; normalise
specs = [s for s in specs]
rows = list(csv.DictReader(open(ROOT / "data" / "cards.csv", encoding="utf-8")))
assert len(specs) == len(rows), (len(specs), len(rows))
for r, s in zip(rows, specs):
    parts = s.split("|")
    r["traits"] = parts[0]
    effs = [p.strip() for p in parts[1:] if p.strip()]
    for k in range(2):
        e, n = (effs[k].split() + ["0"])[:2] if k < len(effs) else ("", "0")
        r[f"e{k + 1}"], r[f"n{k + 1}"] = e, n
fields = ["id", "group", "band", "name", "short", "str", "hp", "uses", "traits", "e1", "n1", "e2", "n2", "ability"]
with open(ROOT / "data" / "cards.csv", "w", newline="", encoding="utf-8") as f:
    w = csv.DictWriter(f, fields)
    w.writeheader()
    w.writerows({k: r.get(k, "") for k in fields} for r in rows)
print("assigned", len(rows))
