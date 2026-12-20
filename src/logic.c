/* STRATEGOS - logic bank (extra blocks 4-6, config C2): rules, the opponent, narration.
 *
 * One action per turn: place a card, attack with a unit, cast with a spellcaster, or invoke a divine favor.
 * Melee: D6 + strength against D6 + strength; the difference is the damage. A 6 is critical: in attack it
 * always wounds, in defence it parries and hits back. Archers and towers roll a D20 on a fixed table,
 * spells a D20 for how well they work. Whoever loses all their heroes (on the field and in hand) loses.
 */
#include "common.h"
#include "cards.h"

#define TESTCAP 60                /* test harness only: a computer-vs-computer game is called here */
enum { YOU, FOE };
enum { A_NONE, A_DEPLOY, A_ATTACK, A_CAST, A_FAVOR, A_DRAW, A_REINF };
#define DECK 32                   /* the cursor item for the deck in the hand row */
enum { P_BEGIN, P_SHOW, P_CHOOSE, P_TARGET, P_ROLL, P_OVER, P_DEAL, P_KEEP };
enum { TG_ACT, TG_EFFECT };       /* choosing a target before acting (can go back) / for a card that has entered */

typedef struct {
  u8 card, str, hp, mx;
  u8 stun, poison, shield, fresh;
  u8 uses, kills, charged, risen;
  u8 pad[4];
} Unit;                           /* 16 bytes */
typedef struct { u8 card, weak; } Held;

/* units: side * 6 + k, k 0-2 front line, 3-5 back line */
Unit un[12];
/* tuning: settled values, and a few kept in variables so the test harness can try others */
#define tune_hero_hp 0
#define tune_cap 99
#define tune_weak_hp 1
#define tune_first 0
#define tune_draw 1
#define tune_heroes 2
#define tune_hp_pct 100
#define tune_hold 0
#define tune_lane 1
#define tune_hrear 5
#define tune_break 0
#define tune_shield1 1
#define tune_through 1
#define tune_hero_pct 100
#define tune_bscreen 1
#define tune_mend1 1
#define tune_melee 1
#define tune_kin 1
u8 tune_fair = 1, tune_mend = 2, tune_dep = 4, tune_guard = 2, tune_deck = 20, tune_deckh = 1, tune_mull = 62, tune_drawv = 10, tune_cover = 20, tune_waste = 8;
Held hand[10];                    /* side * 5 + k */
u8 grave[2][12], gn[2];
static u8 drew_told;
u8 side, round_no, phase, after, timer, extra, skip[2], over;
u8 act_kind, act_src, act_tgt, tg_mode, tg_eff;
u16 limit_hits;                  /* test harness: games decided by the round limit */
u8 cur_r, cur_c, info_dirty, beat, deal_t, mulled, foe_mulled, starter = 1;

#define SIDE(i) ((i) >= 6)
#define BASE(s) ((s) ? 6 : 0)
#define HBASE(s) ((s) ? 5 : 0)
#define ALIVE(i) (un[i].card != NONE)
#define GROUP(i) CARD_GROUP(un[i].card)
#define TRAITS(i) card_traits[un[i].card]
#define IS_HERO(i) (GROUP(i) == G_HERO)

/* ================================================================ narration queue */
#define NQ 8
static char nq[NQ][2][41];
static u8 nq_pen[NQ], nq_die[NQ][2], nq_dk[NQ][2], nq_n, nq_h;
static u8 cur_die[2], cur_dk[2];
/* Each piece of news carries the field as it stood at that moment, so cards are struck and fall on
 * screen when the words say so, not all at once when the rules are done. */
typedef struct { u8 card, str, hp, mx, fl; } Snap;
#define FELL 0x80
#define LEFT 1             /* changed sides: gone from here ... */
#define CAME 2             /* ... and now stands here */
static Snap nq_sn[NQ][12], disp[12], goal[12];
static u8 fell[12], fl_t[12];
static u8 es[12];                    /* everyone's strength, worked out in one pass */
static void strengths(void);
static void snap(Snap *p) {
  u8 i;
  const Unit *u = un;
  strengths();
  for (i = 0; i < 12; i++, p++, u++) {
    p->card = u->card; p->fl = fell[i]; fell[i] = 0;
    if (u->card == NONE) continue;
    p->str = es[i]; p->hp = u->hp; p->mx = u->mx;
    p->fl |= (u->shield ? VF_SHIELD : 0) | (u->stun ? VF_STUN : 0);
  }
}
/* news h is on screen now: what changed since the last one? */
static void tell(u8 h) {
  u8 i, cue = 0;
  Snap *g = nq_sn[h], *d = disp, *o = goal;
  for (i = 0; i < 12; i++, g++, d++, o++) {
    u8 gone;
    if (fl_t[i]) { *d = *o; fl_t[i] = 0; }
    gone = d->card != NONE && (g->fl & FELL);
    g->fl &= ~FELL;
    *o = *g;
    if (g->fl & (LEFT | CAME)) { fl_t[i] = 30; cue = SF_HIT; continue; }   /* it blinks where it stood, then crosses over */
    if (gone) { d->hp = 0; fl_t[i] = 22; cue = SF_DIE; continue; }     /* it stays a moment, spent */
    if (d->card == g->card && g->card != NONE && g->hp < d->hp) { fl_t[i] = 14; if (!cue) cue = SF_HIT; }
    else if (d->card == g->card && g->card != NONE && (g->fl & ~d->fl & VF_STUN)) fl_t[i] = 22;
    *d = *g;
  }
  if (cue) sfx(cue);
}
static char lb[2][41];
static u8 lb_n[2];

static void l_clear(void) { lb[0][0] = lb[1][0] = 0; lb_n[0] = lb_n[1] = 0; }
static void l_add(u8 r, const char *s) {
  while (*s && lb_n[r] < 40) lb[r][lb_n[r]++] = *s++;
  lb[r][lb_n[r]] = 0;
}
static void l_num(u8 r, u8 n) {
  char b[4]; u8 i = 0;
  if (n >= 10) b[i++] = '0' + n / 10;
  b[i++] = '0' + n % 10; b[i] = 0;
  l_add(r, b);
}
static void l_push(u8 pen) {
  u8 k;
  if (nq_n == NQ || (!lb_n[0] && !lb_n[1])) { l_clear(); return; }
  k = (nq_h + nq_n) & (NQ - 1);
  memcpy(nq[k], lb, sizeof lb);
  nq_pen[k] = pen;
  nq_die[k][0] = cur_die[0]; nq_die[k][1] = cur_die[1];
  nq_dk[k][0] = cur_dk[0]; nq_dk[k][1] = cur_dk[1];
  snap(nq_sn[k]);
  nq_n++;
  l_clear();
}
static void say(const char *a, const char *b, u8 pen) {
  l_clear(); l_add(0, a); l_add(1, b); l_push(pen);
}
static u8 pen_of(u8 s) { return s == YOU ? PEN_YOU : PEN_FOE; }
static const char *sname(u8 i) { return card_short[un[i].card]; }
static const char *army(u8 s) { return s == YOU ? "YOUR ARMY" : "STRATEGOS' ARMY"; }
static void l_did(const char *verb, u8 t) { l_add(0, verb); l_add(0, sname(t)); l_add(0, "."); }

/* ================================================================ cards and units */
static u8 cnt_hand(u8 s) { u8 k, n = 0; for (k = 0; k < NHAND; k++) if (hand[HBASE(s) + k].card != NONE) n++; return n; }

u8 deck_n[2], deck_h[2];          /* cards left in each side's deck, and how many of them are heroes */
static u8 heroes_left(u8 s) {
  u8 k, n = deck_h[s];
  for (k = 0; k < 6; k++) if (ALIVE(BASE(s) + k) && IS_HERO(BASE(s) + k)) n++;
  for (k = 0; k < NHAND; k++) { u8 c = hand[HBASE(s) + k].card; if (c != NONE && CARD_GROUP(c) == G_HERO) n++; }
  return n;
}
static u8 field_heroes(u8 s) { u8 k, n = 0; for (k = 0; k < 6; k++) if (ALIVE(BASE(s) + k) && IS_HERO(BASE(s) + k)) n++; return n; }
/* an army needs a leader in the field: with none there, the turn must bring a hero out of the hand */
static u8 hand_heroes(u8 s) { u8 k, n = 0; for (k = 0; k < NHAND; k++) { u8 c = hand[HBASE(s) + k].card; if (c != NONE && CARD_GROUP(c) == G_HERO) n++; } return n; }
static u8 leaderless(u8 s) { return !field_heroes(s) && hand_heroes(s); }
/* no leader anywhere at hand: the army must look for one in the deck */
static u8 seeking(u8 s) { return !field_heroes(s) && !hand_heroes(s) && deck_h[s] && deck_n[s] && cnt_hand(s) < NHAND; }
static u8 units_of(u8 s) { u8 k, n = 0; for (k = 0; k < 6; k++) if (ALIVE(BASE(s) + k)) n++; return n; }

/* strength with the leaders' aura (at most +2) */
static const u16 FOLK_BIT[16] = {0, 1, 2, 4, 8, 16, 32, 64, 128, 256, 512, 1024, 2048, 4096, 8192, 16384};
/* kinship: the card on side s that gives i heart, or NONE. A fighter takes heart from a hero of its own
 * people; a hero stands stronger on the ground of a city of its own people. */
static u8 kin_of(u8 i) {
  u8 k, b = BASE(SIDE(i)), f = card_folk[un[i].card], hero = IS_HERO(i);
  if (!f || !tune_kin || GROUP(i) == G_BUILD) return NONE;
  for (k = 0; k < 6; k++) {
    u8 j = b + k;
    if (j == i || !ALIVE(j) || card_folk[un[j].card] != f) continue;
    if (hero ? GROUP(j) == G_BUILD : IS_HERO(j)) return j;
  }
  return NONE;
}
/* the same for all twelve at once: leaders are counted and the peoples of heroes and cities noted, once a side */
static void strengths(void) {
  u8 s0, k, g, f, l, n;
  u16 tr, bit, heroes, cities;
  const Unit *u;
  for (s0 = 0; s0 < 12; s0 += 6) {
    l = 0; heroes = cities = 0;
    for (k = 0, u = &un[s0]; k < 6; k++, u++) {
      if (u->card == NONE) continue;
      if (card_traits[u->card] & TR_L) l++;
      g = CARD_GROUP(u->card);
      if (g != G_HERO && g != G_BUILD) continue;
      bit = FOLK_BIT[card_folk[u->card]];
      if (g == G_HERO) heroes |= bit; else cities |= bit;
    }
    for (k = 0, u = &un[s0]; k < 6; k++, u++) {
      if (u->card == NONE) continue;
      tr = card_traits[u->card]; g = CARD_GROUP(u->card); f = card_folk[u->card];
      n = l - ((tr & TR_L) ? 1 : 0); if (n > 2) n = 2;
      if (tune_kin && g != G_BUILD && ((g == G_HERO ? cities : heroes) & FOLK_BIT[f])) n++;
      es[s0 + k] = u->str + n;
    }
  }
}
static u8 thinking;                   /* the opponent weighs his moves: nothing on the field changes meanwhile */
static i16 ew[12];
static u8 eff_str(u8 i) {
  if (thinking) return es[i];
  {
  u8 k, b = BASE(SIDE(i)), l = 0;
  for (k = 0; k < 6; k++) if (b + k != i && ALIVE(b + k) && (TRAITS(b + k) & TR_L)) l++;
  return un[i].str + (l > 2 ? 2 : l) + (kin_of(i) != NONE);
  }
}
/* old enemies fight each other harder */
static u8 rivals_(u8 a, u8 t) {
  u8 k, x = un[a].card, y = un[t].card;
  if (!tune_kin) return 0;
  for (k = 0; k < NRIVALS; k++)
    if ((rivals[k][0] == x && rivals[k][1] == y) || (rivals[k][0] == y && rivals[k][1] == x)) return 1;
  return 0;
}
static u8 can_act(u8 i) {
  return ALIVE(i) && !un[i].fresh && !un[i].stun && GROUP(i) != G_BUILD;
}
static u8 casts(u8 i) { return GROUP(i) == G_MAGE && un[i].uses; }
static u8 shoots(u8 i) { return (TRAITS(i) & TR_R) != 0; }
static u8 front_empty(u8 s) { u8 k; for (k = 0; k < 3; k++) if (ALIVE(BASE(s) + k)) return 0; return 1; }
/* can attacker a reach t? the front line screens the back line from melee */
/* a guard covers the card behind it: fliers cannot dive past it */
static u8 covered(u8 t) {
  u8 k = t - BASE(SIDE(t));
  return k >= 3 && ALIVE(t - 3) && (TRAITS(t - 3) & TR_G);
}
/* what stands in front screens the card behind it; a building does so only if it is a wall (guards) */
static u8 screens(u8 f) { return ALIVE(f) && (GROUP(f) != G_BUILD || (TRAITS(f) & TR_G) || !tune_bscreen); }
/* late in the battle the lines break: nothing is screened any more */
static u8 broken(void) { return tune_break && round_no >= tune_break; }
/* a fighter in the rear strikes only when nothing stands in front of it; shooters and fliers always can */
static u8 can_strike(u8 a) {
  return (a - BASE(SIDE(a))) < 3 || broken() || shoots(a) || (TRAITS(a) & TR_F) || !screens(a - 3);
}
static u8 reach(u8 a, u8 t) {
  if (!ALIVE(t) || SIDE(a) == SIDE(t) || !can_strike(a)) return 0;
  if (shoots(a)) return 1;
  if ((TRAITS(a) & TR_F) && !covered(t)) return 1;
  if ((t - BASE(SIDE(t))) < 3 || broken()) return 1;
  return tune_lane ? !screens(t - 3) : front_empty(SIDE(t));
  /* a card in the rear is screened only by the card directly in front of it */
}

/* A card that fights may change lines instead: into an empty place, or changing places with the ally in its own lane.
 * On its own place it stands still. The rear is not a prison, nor the front a sentence. */
static u8 movable(u8 a, u8 t) {
  u8 x = a - BASE(SIDE(a)), y = t - BASE(SIDE(a));
  return y < 6 && (x == y || ((x < 3) != (y < 3) && (!ALIVE(t) || x == y + 3 || y == x + 3)));
}

/* ---------------------------------------------------------------- dealing (rules: a D20 per card) */
static const u8 GROUP_W[6] = {3, 3, 2, 1, 1, 1};
static u8 pick(u8 g, u8 b) { u8 i = (g << 2) | b; return band_first[i] + rnd(band_count[i]); }
/* The D20 that sets each card's band is rolled once for both armies: your third card and Strategos'
 * third card come from the same roll, so neither side is dealt a stronger army, only a different one. */
#define NSEQ 48
static u8 seq[NSEQ], nd[2];
static void draw_card(u8 s, u8 k, u8 force) {   /* force: NONE = any group, G_HERO = a hero, G_UNIT = anything else */
  u8 d = tune_fair ? seq[nd[s]++ % NSEQ] : rnd(20) + 1, b, g = 0, w = rnd(11);
  if (force == G_UNIT) { w = rnd(8); g = 1; }
  while (w >= GROUP_W[g]) { w -= GROUP_W[g]; g++; }
  if (force == G_HERO) g = G_HERO;
  b = d <= 10 ? 0 : d <= 15 ? 1 : d <= 18 ? 2 : 3;
  hand[HBASE(s) + k].weak = d <= 5;
  hand[HBASE(s) + k].card = pick(g, b);
}
static u8 draw_one(u8 s) {           /* the deck is a real pile: heroes come out of it at the rate they are in it */
  u8 k, hero;
  if (!deck_n[s]) return 0;
  for (k = 0; k < NHAND; k++) if (hand[HBASE(s) + k].card == NONE) {
    hero = rnd(deck_n[s]) < deck_h[s] || (deck_h[s] && !field_heroes(s) && !hand_heroes(s));   /* a leaderless army goes looking for one */
    draw_card(s, k, hero ? G_HERO : G_UNIT);
    deck_n[s]--; if (hero) deck_h[s]--;
    return 1;
  }
  return 0;
}
static void deal(u8 s) {
  u8 k, heroes = 0;
  for (k = 0; k < NHAND; k++) { draw_card(s, k, NONE); if (CARD_GROUP(hand[HBASE(s) + k].card) == G_HERO) heroes++; }
  while (heroes < tune_heroes) {      /* every hand opens with this many heroes */
    u8 h = rnd(NHAND), c = hand[HBASE(s) + h].card;
    if (CARD_GROUP(c) == G_HERO) continue;
    hand[HBASE(s) + h].card = pick(G_HERO, CARD_BAND(c));
    heroes++;
  }
}
static u8 held_str(const Held *h) { u8 v = card_str[h->card]; return h->weak && v > 1 ? v - 1 : v; }
/* (written this way on purpose: sdcc -SO3 dropped the card_hp load from a plainer version) */
static u8 card_hp_of(u8 c) {
  u16 v = (u16)card_hp[c] * (CARD_GROUP(c) == G_HERO ? tune_hero_pct : tune_hp_pct) / 100;
  if (!v) v = 1;
  return (u8)v + (CARD_GROUP(c) == G_HERO ? tune_hero_hp : 0);
}
static u8 held_hp(const Held *h) {
  u8 v = card_hp_of(h->card);
  if (h->weak && v > tune_weak_hp + 1) v -= tune_weak_hp;
  return v;
}

/* a free place: the line the card prefers, else the other one */
static u8 free_place(u8 s, u8 back) {
  u8 k, b = BASE(s) + (back ? 3 : 0);
  for (k = 0; k < 3; k++) if (!ALIVE(b + k)) return b + k;
  b = BASE(s) + (back ? 0 : 3);
  for (k = 0; k < 3; k++) if (!ALIVE(b + k)) return b + k;
  return NONE;
}
/* units and beasts can join an ally when the field is full, twice per ally at most */
static u8 can_join(u8 card) { u8 g = CARD_GROUP(card); return g == G_UNIT || g == G_BEAST; }   /* never a hero: it would leave the count */
#define JOINED(i) un[i].pad[1]
#define TOLD(i) un[i].pad[2]        /* what it does every turn is told the first time only */
static u8 joinable(u8 t) { return ALIVE(t) && GROUP(t) != G_BUILD && JOINED(t) < 2; }
static u8 wants_back(u8 card) { return CARD_GROUP(card) == G_MAGE || (card_traits[card] & (TR_R | TR_W)); }
u8 place_at = NONE;                  /* a chosen place for the next card put down, or NONE */
/* where a card is best placed: heroes, casters and shooters behind a screen, fighters in front of a hero */
static u8 good_place(u8 s, u8 card) {
  u8 k, b = BASE(s), best = NONE; i8 bv = -100;
  u8 rear = wants_back(card) || (CARD_GROUP(card) == G_HERO && card_str[card] < tune_hrear);   /* only the frail heroes hide */
  for (k = 0; k < 6; k++) {
    i8 v;
    if (ALIVE(b + k)) continue;
    if (k >= 3) v = rear ? (screens(b + k - 3) ? 6 : 3) : -2;
    else v = rear ? (CARD_GROUP(card) == G_HERO ? 1 : 0) : 4 + (ALIVE(b + k + 3) && IS_HERO(b + k + 3) ? 3 : 0) - (ALIVE(b + k + 3) ? 0 : 1);
    if (v > bv) { bv = v; best = b + k; }
  }
  return best;
}
static u8 put_unit(u8 s, u8 card, u8 str, u8 hp) {
  u8 i = place_at < 12 && SIDE(place_at) == s && !ALIVE(place_at) ? place_at : free_place(s, wants_back(card));
  place_at = NONE;
  Unit *u;
  if (i == NONE) return NONE;
  u = &un[i];
  memset(u, 0, sizeof(Unit));
  u->card = card; u->str = str; u->hp = u->mx = hp;
  u->fresh = 1;
  u->uses = card_uses[card];
  return i;
}

/* ================================================================ damage */
static u8 r_venom, r_grow, r_dmg, r_kill, r_block, r_rise, r_hero, r_build;   /* what the last blow did */
static void kill(u8 t) {
  u8 s = SIDE(t);
  r_hero = IS_HERO(t); r_build = GROUP(t) == G_BUILD;
  if ((TRAITS(t) & TR_X) && !un[t].risen) {
    un[t].risen = 1; un[t].hp = (un[t].mx + 1) >> 1; r_rise = 1;
    return;
  }
  if (gn[s] < 12 && un[t].card < NREAL) grave[s][gn[s]++] = un[t].card;
  un[t].card = NONE;
  fell[t] = FELL;
}
/* src: the unit that strikes, or NONE */
static void hurt(u8 t, u8 dmg, u8 src) {
  r_venom = r_grow = 0;
  r_dmg = r_kill = r_block = r_rise = r_hero = r_build = 0;
  if (!ALIVE(t) || !dmg) return;
  if (src != NONE) {
    if ((TRAITS(src) & TR_B) && GROUP(t) == G_BEAST) dmg += 2;
    if ((TRAITS(src) & TR_S) && GROUP(t) == G_BUILD) dmg += 2;
    if (TRAITS(src) & TR_P) { if (!un[t].poison) r_venom = 1; un[t].poison = 2; }
  }
  if ((TRAITS(t) & TR_A) && dmg > 1) dmg--;
  if (un[t].shield) {                  /* a shield takes this much off every blow until its turn comes again */
    if (dmg <= un[t].shield) { r_block = 1; return; }
    dmg -= un[t].shield; r_block = 2;
  }
  if (dmg > tune_cap) dmg = tune_cap;
  r_dmg = dmg;
  if (dmg >= un[t].hp) {
    r_kill = 1;
    kill(t);
    if (src != NONE && ALIVE(src) && (TRAITS(src) & TR_K) && un[src].kills < 3) { un[src].kills++; un[src].str++; r_grow = 1; }
  } else un[t].hp -= dmg;
}

/* the outcome of the last blow, in words */
static void outcome(u8 t, const char *tn) {
  if (r_block == 1) l_add(1, "A SHIELD TOOK THE BLOW.");
  else if (r_kill) {
    l_add(1, tn);
    l_add(1, r_rise ? " FELL, AND ROSE AGAIN!" : r_hero ? " FELL. A HERO IS LOST." : r_build ? " CRUMBLED." : " FELL.");
  } else if (!r_dmg) { l_add(1, tn); l_add(1, " HELD FIRM."); }
  else if (r_block) l_add(1, "THE SHIELD SOFTENED THE BLOW.");
  else l_add(1, r_dmg == 1 ? "A GLANCING BLOW." : r_dmg <= 3 ? "A CLEAN HIT." : r_dmg <= 5 ? "A HEAVY BLOW." : "A CRUSHING BLOW.");
  if (r_venom && !r_kill && ALIVE(t)) l_add(1, " POISONED!");
}
/* a fighter who feeds on victories has just had one */
static void grew(u8 a) {
  if (!r_grow) return;
  l_clear(); l_add(0, sname(a)); l_add(0, " GREW STRONGER WITH THE KILL."); l_push(pen_of(SIDE(a)));
}

/* ================================================================ effects */
static u8 targets_foe(u8 e) {
  return e == E_DMG || e == E_WEAK || e == E_STUN || e == E_CONVERT || e == E_SLAY || e == E_SLAYHERO
      || e == E_DRAIN || e == E_VENOM;
}
static u8 targets_ally(u8 e) { return e == E_HEAL || e == E_SHIELD; }
static u8 needs_target(u8 e) { return targets_foe(e) || targets_ally(e); }
/* can effect e of side s land on unit t? */
static u8 legal(u8 e, u8 s, u8 t) {
  if (!ALIVE(t)) return 0;
  if (e == E_HEAL) return SIDE(t) == s && un[t].hp < un[t].mx;     /* only the wounded */
  if (targets_ally(e)) return SIDE(t) == s;
  if (SIDE(t) == s) return 0;
  if (e == E_CONVERT || e == E_SLAY) return !IS_HERO(t);
  if (e == E_SLAYHERO) return IS_HERO(t);
  return 1;
}
static u8 any_legal(u8 e, u8 s) { u8 t; for (t = 0; t < 12; t++) if (legal(e, s, t)) return 1; return 0; }

/* ---------------------------------------------------------------- the opponent's sense of worth */
static i16 worth(u8 i) {
  i16 w;
  if (thinking == 2) return ew[i];
  w = eff_str(i) * 3 + un[i].hp * 2;
  {
  u16 tr = TRAITS(i);
  while (tr) { if (tr & 1) w += 3; tr >>= 1; }
  }
  if (IS_HERO(i)) w += heroes_left(SIDE(i)) == 1 ? 250 : 30;
  if (casts(i)) w += un[i].uses * 6;
  return w;
}
/* value of taking d hit points off t */
static i16 dmg_value(u8 t, u8 d) {
  if (!d) return 0;
  if ((TRAITS(t) & TR_A) && d > 1) d--;
  if (d <= un[t].shield) return 1;
  d -= un[t].shield;
  if (d > tune_cap) d = tune_cap;
  if (d >= un[t].hp) return worth(t) + 10;
  return (i16)d * worth(t) / un[t].mx;
}

static u8 best_t;
static i16 effect_value(u8 e, u8 n, u8 s, u8 actor) {
  u8 t, o = s ^ 1, b = BASE(o), a = BASE(s), k, c = 0;
  i16 v = 0, best = -1, sum = 0, top[3] = {0, 0, 0};
  best_t = NONE;
  for (k = 0; k < 6; k++) if (ALIVE(a + k)) c++;
  switch (e) {
  case E_STR: return n * 4 * (c + 1);
  case E_HP: return n * 2 * (c + 1);
  case E_EXTRA: return c ? 14 : 4;    /* one more action is worth little with nothing on the field */
  case E_DRAW: { u8 r = NHAND - cnt_hand(s); return (n < r ? n : r) * 10; }
  case E_SUMMON: return free_place(s, 0) == NONE ? 0 : 20 + n * 3;
  case E_SKIP: return 25;
  case E_LORE:
    for (k = 0; k < 6; k++) if (ALIVE(a + k) && GROUP(a + k) == G_MAGE) sum += n * 12;
    for (k = 0; k < NHAND; k++) { u8 h = hand[HBASE(s) + k].card; if (h != NONE && CARD_GROUP(h) == G_MAGE) sum += n * 6; }
    return sum;
  case E_STEAL: return cnt_hand(o) ? 14 : 0;
  case E_REVIVE: return gn[s] && free_place(s, 0) != NONE ? 30 : 0;
  case E_STUNALL: for (k = 0; k < 6; k++) if (ALIVE(b + k) && GROUP(b + k) != G_BUILD) sum += eff_str(b + k) * 2; return sum;
  case E_WEAKALL: for (k = 0; k < 6; k++) if (ALIVE(b + k) && un[b + k].str > 1) sum += n * 4; return sum;
  case E_SHIELDALL: for (k = 0; k < 6; k++) if (ALIVE(a + k) && un[a + k].shield < n) sum += worth(a + k) * (n - un[a + k].shield) / 12; return sum;
  case E_HEALALL:
    for (k = 0; k < 6; k++) if (ALIVE(a + k)) { u8 m = un[a + k].mx - un[a + k].hp; sum += (i16)(m < n ? m : n) * worth(a + k) / un[a + k].mx; }
    return sum;
  case E_ALL: case E_CULL:
    for (k = 0; k < 6; k++) if (ALIVE(b + k)) {
      if (e == E_ALL) sum += dmg_value(b + k, n);
      else if (un[b + k].hp <= n) sum += worth(b + k) + 10;
    }
    return sum;
  case E_MULTI:
    for (k = 0; k < 6; k++) if (ALIVE(b + k)) {
      v = dmg_value(b + k, n);
      if (v > top[0]) { top[2] = top[1]; top[1] = top[0]; top[0] = v; }
      else if (v > top[1]) { top[2] = top[1]; top[1] = v; }
      else if (v > top[2]) top[2] = v;
    }
    return top[0] + top[1] + top[2];
  }
  /* one target */
  for (t = 0; t < 12; t++) {
    if (!legal(e, s, t)) continue;
    switch (e) {
    case E_DMG: v = dmg_value(t, n); break;
    case E_DRAIN: v = dmg_value(t, n) + n * 2; break;
    case E_VENOM: v = (i16)(n < un[t].hp ? n : un[t].hp - 1) * worth(t) / un[t].mx; break;
    case E_WEAK: v = un[t].str > 1 ? (un[t].str - 1 < n ? un[t].str - 1 : n) * 4 : 0; break;
    case E_STUN: v = GROUP(t) == G_BUILD || un[t].stun ? 0 : eff_str(t) * 2 * n; break;
    case E_CONVERT: v = free_place(s, 0) == NONE ? 0 : worth(t) * 2; break;
    case E_SLAY: case E_SLAYHERO: v = worth(t) + 10; break;
    case E_HEAL: { u8 m = un[t].mx - un[t].hp; v = (i16)(m < n ? m : n) * worth(t) / un[t].mx; } break;
    case E_SHIELD: v = un[t].shield >= n ? 0 : worth(t) * (n - un[t].shield) / 12; break;
    }
    if (v > best) { best = v; best_t = t; }
  }
  (void)actor;
  return best < 0 ? 0 : best;
}

/* ---------------------------------------------------------------- applying an effect */
static void place_summon(u8 s, u8 tok) {
  u8 c = TOKEN0 + tok, i = put_unit(s, c, card_str[c], card_hp[c]);
  l_add(1, card_short[c]);
  l_add(1, i == NONE ? " FOUND NO ROOM." : " JOINED THE FIELD.");
  l_push(pen_of(s));
}
static u8 was_hp[6], was_rose[6];
static u8 hit_kind(u8 s, const u8 *was, u8 k) {  /* 2 fell, 1 wounded, 0 untouched */
  u8 i = BASE(s) + k;
  if (was[k] == NONE) return 0;
  if (!ALIVE(i)) return 2;
  return un[i].hp < was_hp[k];
}
static void fallen_list(u8 s, const u8 *was) {   /* who fell to a sweep, or else who was hurt */
  static const char *const NUM[7] = {"", "ONE", "TWO", "THREE", "FOUR", "FIVE", "SIX"};
  u8 k, n = 0, m = 0, want;
  for (k = 0; k < 6; k++) if (hit_kind(s, was, k) == 2) n++;
  /* A returning card can finish with more life than before the sweep. */
  for (k = 0; k < 6; k++) {
    u8 i = BASE(s) + k;
    if (was[k] != NONE && ALIVE(i) && was_rose[k] != un[i].risen) {
      if (!n) { l_add(1, sname(i)); l_add(1, " FELL, AND ROSE AGAIN!"); return; }
      l_add(1, "SOME FELL. "); l_add(1, sname(i)); l_add(1, " ROSE AGAIN!"); return;
    }
  }
  want = n ? 2 : 1;
  if (!n) for (k = 0; k < 6; k++) if (hit_kind(s, was, k) == 1) n++;
  if (!n) return;
  if (n > 2) { l_add(1, NUM[n]); l_add(1, " FOES"); }
  else for (k = 0; k < 6; k++) if (hit_kind(s, was, k) == want) {
    if (m++) l_add(1, " AND ");
    l_add(1, card_short[was[k]]);
  }
  l_add(1, want == 2 ? " FELL." : n == 1 ? " WAS WOUNDED." : " WERE WOUNDED.");
  if (want == 2) for (k = 0; k < 6; k++) if (hit_kind(s, was, k) == 2 && CARD_GROUP(was[k]) == G_HERO) { l_add(1, " HERO LOST."); break; }
}

static u8 who;                     /* the side acting */
/* nobody to heal: a spell or a god that was called says so, a gift on entering is silent */
static u8 second;                    /* the second gift of a card: nothing to add if it changes nothing */
static void unhurt(void) {
  if (second || (act_kind != A_CAST && act_kind != A_FAVOR)) { l_clear(); return; }
  l_add(1, "BUT NO ALLY WAS WOUNDED."); l_push(pen_of(who));
}
static void in_vain(const char *s) {        /* only the first gift says it came to nothing: the second may follow a success */
  if (second) { l_clear(); return; }
  l_add(1, s); l_push(pen_of(who));
}
static u8 raised;                    /* the card being played has already raised one */
static void apply(u8 e, u8 n, u8 t, u8 actor, const char *title) {
  u8 o = who ^ 1, b = BASE(o), a = BASE(who), k, was[6];
  if (e == E_NONE) return;
  l_clear();
  l_add(0, title);
  if (needs_target(e)) {
    if (t == NONE || !legal(e, who, t)) { effect_value(e, n, who, actor); t = best_t; }
    if (t == NONE) {
      if (e == E_HEAL) { unhurt(); return; }
      in_vain("BUT FOUND NO TARGET."); return;
    }
  }
  for (k = 0; k < 6; k++) { was[k] = un[b + k].card; was_hp[k] = un[b + k].hp; was_rose[k] = un[b + k].risen; }
  if ((e == E_STR || e == E_HP || e == E_SHIELDALL) && !units_of(who)) { in_vain("BUT NO ALLY STOOD ON THE FIELD."); return; }
  if ((e == E_ALL || e == E_MULTI || e == E_CULL || e == E_WEAKALL || e == E_STUNALL) && !units_of(o)) { in_vain("BUT NO FOE STOOD ON THE FIELD."); return; }
  if (e == E_DMG || e == E_DRAIN) { l_add(0, " STRUCK "); l_add(0, card_short[was[t - b]]); l_add(0, "."); }
  switch (e) {
  case E_DMG: hurt(t, n, NONE); outcome(t, card_short[was[t - b]]); break;
  case E_DRAIN:
    hurt(t, n, NONE); outcome(t, card_short[was[t - b]]);
    if (actor != NONE && ALIVE(actor) && r_dmg) {   /* the stolen life is its own now: it grows on it */
      un[actor].mx += r_dmg; un[actor].hp += r_dmg;
      l_push(pen_of(who)); l_add(0, card_short[un[actor].card]); l_add(1, "GREW ON THE STOLEN LIFE.");
    }
    break;
  case E_ALL: case E_MULTI: {
    u8 m = e == E_ALL ? 6 : 3;
    for (k = 0; k < 6 && m; k++) {
      u8 best = NONE; i16 bv = -1, v;
      u8 j;
      for (j = 0; j < 6; j++) if (ALIVE(b + j) && was[j] != NONE && !(un[b + j].pad[0])) { v = dmg_value(b + j, n); if (v > bv) { bv = v; best = b + j; } }
      if (best == NONE) break;
      un[best].pad[0] = 1;
      hurt(best, n, NONE);
      m--;
    }
    for (k = 0; k < 12; k++) un[k].pad[0] = 0;
    l_add(0, e == E_ALL ? " STRUCK EVERY FOE." : !m ? " STRUCK THREE FOES." : m == 1 ? " STRUCK TWO FOES." : " STRUCK A FOE.");
    fallen_list(o, was);
    if (!lb_n[1]) l_add(1, "BUT THE SHIELDS HELD.");
    l_push(pen_of(who));
    return;
  }
  case E_CULL:
    for (k = 0; k < 6; k++) if (ALIVE(b + k) && un[b + k].hp <= n) kill(b + k);
    l_add(0, " SWEPT THE FIELD.");
    fallen_list(o, was);
    if (!lb_n[1]) l_add(1, "NONE WERE WEAK ENOUGH TO FALL.");
    l_push(pen_of(who));
    return;
  case E_HEAL: un[t].hp += n; if (un[t].hp > un[t].mx) un[t].hp = un[t].mx; l_did(" HEALED ", t); sfx(SF_PLACE); break;
  case E_HEALALL:
  {
    u8 m = 0;
    for (k = 0; k < 6; k++) if (ALIVE(a + k) && un[a + k].hp < un[a + k].mx) {
      m++; un[a + k].hp += n; if (un[a + k].hp > un[a + k].mx) un[a + k].hp = un[a + k].mx;
    }
    if (!m && lb_n[1] == 0) { unhurt(); break; }
    l_add(1, m ? "THE WOUNDED WERE HEALED." : "");
  } break;
  case E_STR:
    for (k = 0; k < 6; k++) if (ALIVE(a + k)) { un[a + k].str += n; if (un[a + k].str > 15) un[a + k].str = 15; }
    l_add(1, army(who)); l_add(1, " GREW STRONGER."); break;
  case E_HP:
    for (k = 0; k < 6; k++) if (ALIVE(a + k)) {
      if (un[a + k].mx < 12) { un[a + k].mx += n; if (un[a + k].mx > 12) un[a + k].mx = 12; }      /* never less than it had */
      un[a + k].hp += n; if (un[a + k].hp > un[a + k].mx) un[a + k].hp = un[a + k].mx;
    }
    l_add(1, army(who)); l_add(1, " GREW HARDIER."); break;
  case E_WEAK: un[t].str = un[t].str > n ? un[t].str - n : 1; if (!un[t].str) un[t].str = 1; l_did(" WEAKENED ", t); break;
  case E_WEAKALL:
    for (k = 0; k < 6; k++) if (ALIVE(b + k)) un[b + k].str = un[b + k].str > n ? un[b + k].str - n : 1;
    l_add(1, army(o)); l_add(1, " LOST HEART."); break;
  case E_STUN: un[t].stun += n; l_did(" STUNNED ", t);
    l_add(1, sname(t)); l_add(1, " CANNOT ACT FOR "); l_num(1, un[t].stun); l_add(1, un[t].stun == 1 ? " TURN." : " TURNS."); break;
  case E_STUNALL:
    for (k = 0; k < 6; k++) if (ALIVE(b + k)) un[b + k].stun += n;
    l_add(1, army(o)); l_add(1, " STOOD FROZEN."); break;
  case E_EXTRA: extra++; l_add(1, "ONE MORE ACTION!"); break;
  case E_DRAW: { u8 d = 0; while (n-- && draw_one(who)) d++; l_add(1, d == 1 ? "A NEW CARD CAME TO HAND." : d ? "NEW CARDS CAME TO HAND." : deck_n[who] ? "BUT THE HAND WAS FULL." : "BUT THE DECK WAS EMPTY."); } break;
  case E_SUMMON: place_summon(who, n); return;
  case E_SHIELD: if (un[t].shield < n) un[t].shield = n; l_did(" SHIELDED ", t); break;
  case E_SHIELDALL:
    for (k = 0; k < 6; k++) if (ALIVE(a + k) && un[a + k].shield < n) un[a + k].shield = n;
    l_add(1, "SHIELDS ROSE OVER "); l_add(1, army(who)); l_add(1, "."); break;
  case E_CONVERT: {
    u8 i = free_place(who, wants_back(un[t].card));
    if (i == NONE) { l_add(1, "BUT THERE WAS NO ROOM FOR "); l_add(1, sname(t)); l_add(1, "."); break; }
    l_did(" WON OVER ", t);
    if (who == FOE) l_add(1, "YOUR ");
    l_add(1, sname(t));
    fell[t] = LEFT; fell[i] = CAME;
    un[i] = un[t]; un[i].fresh = 1; un[i].stun = 0; un[t].card = NONE;
    l_add(1, who == FOE ? " NOW FIGHTS FOR STRATEGOS!" : " NOW FIGHTS FOR YOU!");
  } break;
  case E_SLAY: case E_SLAYHERO:
    l_did(" DESTROYED ", t);
    un[t].risen = 1; kill(t);
    break;
  case E_REVIVE: {
    u8 c, i;
    if (!gn[who]) { in_vain("BUT NONE HAD FALLEN."); return; }
    c = grave[who][--gn[who]];
    i = put_unit(who, c, card_str[c], card_hp_of(c));
    if (i == NONE) {
      gn[who]++;
      if (!raised) { in_vain("BUT THERE WAS NO ROOM."); return; }
      l_add(1, "THERE WAS NO ROOM FOR ANOTHER."); break;
    }
    raised = 1;
    l_add(1, card_short[c]); l_add(1, " ROSE AGAIN!");
  } break;
  case E_SKIP: skip[o] = 1; l_add(1, o == YOU ? "YOU WILL LOSE A TURN." : "STRATEGOS WILL LOSE A TURN."); break;
  case E_STEAL: {
    u8 j, c = NONE;
    for (j = 0; j < NHAND; j++) if (hand[HBASE(o) + j].card != NONE) { c = j; if (rnd(2)) break; }
    if (c == NONE) { l_add(1, "BUT THE FOE'S HAND WAS EMPTY."); break; }
    for (j = 0; j < NHAND; j++) if (hand[HBASE(who) + j].card == NONE) { hand[HBASE(who) + j] = hand[HBASE(o) + c]; break; }
    hand[HBASE(o) + c].card = NONE;
    l_add(1, o == YOU ? "A CARD WAS STOLEN FROM YOUR HAND." : "A CARD WAS STOLEN FROM STRATEGOS.");
  } break;
  case E_LORE: {
    u8 m = 0;
    for (k = 0; k < 6; k++) if (ALIVE(a + k) && GROUP(a + k) == G_MAGE) { un[a + k].uses += n; m++; }
    l_add(1, m ? "THE CASTERS LEARNED NEW SPELLS." : "ITS HALLS AWAIT A CASTER.");
  } break;
  case E_VENOM: un[t].poison += n; l_did(" POISONED ", t); break;
  }
  l_push(pen_of(who));
}
/* both effects of a card; spells pass a power change (-1, 0, +1) */
static void apply_card(u8 card, u8 t, u8 actor, i8 pw, const char *title) {
  const u8 *e = card_e[card];
  u8 n1 = e[1], n2 = e[3];
  if (n1 && (i8)n1 + pw > 0) n1 += pw;
  if (n2 && (i8)n2 + pw > 0) n2 += pw;
  if (e[0] == E_SUMMON) n1 = e[1];
  if (e[2] == E_SUMMON) n2 = e[3];
  raised = 0;
  apply(e[0], n1, t, actor, title);
  if (e[2] == E_SLAY) t = NONE;            /* two kills: the second picks its own */
  second = 1; apply(e[2], n2, t, actor, title); second = 0;
}
static u8 card_target_eff(u8 card) {        /* the effect that needs aiming, if any */
  const u8 *e = card_e[card];
  if (needs_target(e[0])) return e[0];
  if (needs_target(e[2])) return e[2];
  return E_NONE;
}

/* ================================================================ dice */
static u8 r_kind[2], r_stop[2], r_wait, r_spin;
/* The dice are thrown by the action itself: they tumble, slow down and settle on their own,
 * the striker's first. r_wait counts frames to the first stop, r_spin frames since the throw. */
static void start_roll(u8 k0, u8 k1) {
  r_kind[0] = k0; r_kind[1] = k1;
  r_stop[0] = !k0; r_stop[1] = !k1;
  r_wait = autoplay ? 1 : (watch ? 60 : 16) + rnd(6);       /* watching: time to see who meets whom */ r_spin = 0;
  cur_dk[0] = k0; cur_dk[1] = k1;
  phase = P_ROLL;
}

/* ================================================================ actions */
static void finish(void);
static void resolve(void);
static void compact(void);

/* the damage of one melee blow. The dice decide whether it lands; the striker's strength decides how hard:
 * half its strength, rounded up, and one more on a six. A six that misses still grazes. */
static u8 blow(u8 a, u8 A, u8 D, u8 da) {
  if (!tune_melee) { u8 d = A > D ? A - D : 0; if (da == 6 && !d) d = 1; return d; }
  if (A >= D) return (eff_str(a) + 1) / 2 + (da == 6);
  return da == 6;
}
static void melee_once(u8 a, u8 t, u8 da, u8 dd, u8 first) {
  u8 A = da + eff_str(a) + 1, D = dd + eff_str(t), dmg = 0, tc = un[t].card, charging = 0;   /* +1: the striker has the edge */
  const char *tn = card_short[tc], *an = sname(a);
  if (first && (TRAITS(a) & TR_C) && !un[a].charged && !(TRAITS(t) & TR_G)) { A += 2; un[a].charged = 1; charging = 1; }   /* guards stop a charge */
  if (TRAITS(t) & TR_G) D += tune_guard;
  if (GROUP(t) == G_BUILD) D += 1;
  if (rivals_(a, t)) {
    A += 2;
    if (first) { l_clear(); l_add(0, an); l_add(0, " AND "); l_add(0, tn); l_add(0, " MEET AGAIN."); l_push(pen_of(SIDE(a))); }
  }
  l_clear();
  l_add(0, sname(a));
  l_add(0, !first ? " STRUCK AGAIN AT " : charging ? " CHARGED " :
         (TRAITS(a) & TR_F) ? " SWOOPED ON " : GROUP(a) == G_BEAST ? " TORE AT " : " STRUCK AT ");
  l_add(0, tn); l_add(0, ".");
  if (dd == 6 && da != 6) {
    l_add(1, tn); l_add(1, " PARRIED AND HIT BACK.");
    l_push(pen_of(SIDE(a)));
    hurt(a, 1, NONE);
    if (r_kill) { l_clear(); l_add(0, an); l_add(0, r_rise ? " FELL, AND ROSE AGAIN!" : " FELL TO THE RIPOSTE."); l_push(pen_of(SIDE(t))); }
    return;
  }
  dmg = blow(a, A, D, da);
  {
    u8 hp0 = un[t].hp;
    hurt(t, dmg, a);
    outcome(t, tn);
    l_push(pen_of(SIDE(a)));
    grew(a);
    if (r_kill && !r_rise && (TRAITS(a) & TR_T) && r_dmg > hp0) {      /* trample: the rest goes on */
      u8 k, b = BASE(SIDE(t)), rest = r_dmg - hp0;
      for (k = 0; k < 6; k++) if (ALIVE(b + k)) {
        const char *n2 = sname(b + k);
        l_clear(); l_add(0, sname(a)); l_add(0, " TRAMPLED "); l_add(0, n2); l_add(0, ".");
        hurt(b + k, rest, NONE); outcome(b + k, n2); l_push(pen_of(SIDE(a)));
        break;
      }
    } else if (tune_through && r_kill && !r_rise && r_dmg > hp0 && t - BASE(SIDE(t)) < 3 && ALIVE(t + 3)) {
      /* a breakthrough: the blow that fells the front card carries on to the one behind it */
      const char *n2 = sname(t + 3);
      l_clear(); l_add(0, sname(a)); l_add(0, " BROKE THROUGH TO "); l_add(0, n2); l_add(0, ".");
      hurt(t + 3, r_dmg - hp0, NONE); outcome(t + 3, n2); l_push(pen_of(SIDE(a)));
    }
  }
}
/* a D20 for archers and towers: 1-5 miss, then 1, 2, 3 and a 4 on a twenty */
static const u8 SHOT[21] = {0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 2, 2, 2, 2, 2, 3, 3, 3, 4};
static void shot(u8 a, u8 t, u8 d20, const char *verb) {
  u8 dmg = SHOT[d20];
  const char *tn = sname(t);
  if (dmg && eff_str(a) >= 7) dmg++;
  if (dmg && (TRAITS(t) & TR_F)) dmg++;          /* arrows bring fliers down */
  if (dmg && rivals_(a, t)) dmg++;
  l_clear(); l_add(0, sname(a)); l_add(0, verb); l_add(0, tn); l_add(0, ".");
  if (d20 <= 5) l_add(1, "THE SHOTS WENT WIDE.");
  else if (!dmg) l_add(1, "BUT MISSED.");
  else { hurt(t, dmg, a); outcome(t, tn); }
  l_push(pen_of(SIDE(a)));
  if (d20 > 5 && dmg) grew(a);
}

static u8 dval(u8 s) { return cur_die[s]; }
static u8 r_again, r_tc;              /* a second blow waits for its own throw */
static void resolve(void) {
  u8 a = act_src, t = act_tgt, s = who;
  cur_dk[0] = r_kind[0]; cur_dk[1] = r_kind[1];
  if (act_kind == A_ATTACK) {
    if (shoots(a)) shot(a, t, dval(s), " SHOT AT ");
    else {
      if (r_again) {
        r_again = 0;
        if (ALIVE(a) && ALIVE(t) && un[t].card == r_tc) melee_once(a, t, dval(s), dval(s ^ 1), 0);
      } else {
        r_tc = un[t].card;
        melee_once(a, t, dval(s), dval(s ^ 1), 1);
        if (ALIVE(a) && (TRAITS(a) & TR_TWICE) && un[t].card == r_tc && ALIVE(t)) {
          r_again = 1;                      /* the dice are thrown again, after the first blow is told */
          start_roll(6, 6);
          after = P_ROLL; phase = P_SHOW;
          return;
        }
      }
    }
    if (ALIVE(a)) un[a].fresh = 1;          /* acted: rests until its side's next turn */
  } else if (act_kind == A_CAST) {
    u8 d = dval(s), c = un[a].card;
    i8 pw = d >= 18 ? 1 : d >= 10 ? 0 : -1;
    un[a].uses--;
    un[a].fresh = 1;
    if (d <= 4) {                     /* one roll in five fails, whatever the spell */
      say(card_short[c], d == 1 ? "THE SPELL TURNED ON ITS CASTER." : "BUT THE SPELL FIZZLED.", pen_of(s));
      if (d == 1) {
        hurt(a, 1, NONE);
        if (r_kill) { l_clear(); l_add(0, card_short[c]); l_add(0, r_rise ? " FELL, AND ROSE AGAIN!" : " FELL."); l_push(pen_of(s)); }
      }
    } else {
      if (d >= 18) say(card_short[c], "CAST WITH GREAT POWER!", pen_of(s));
      apply_card(c, t, a, pw, card_short[c]);
    }
  }
  finish();
}

/* towers, poison, healing at the start of a side's turn */
static void turn_start(void) {
  if (tune_shield1) { u8 k; for (k = 0; k < 6; k++) un[BASE(who) + k].shield = 0; }   /* shields last one round */
  u8 k, b = BASE(who), j;
  for (k = 0; k < 6; k++) {
    u8 i = b + k;
    if (!ALIVE(i)) continue;
    un[i].fresh = 0;
    if (un[i].poison) {
      const char *n = sname(i);
      un[i].poison--;
      hurt(i, 1, NONE);
      l_clear(); l_add(0, n); l_add(0, " SUFFERED FROM POISON.");
      if (r_kill) { l_add(1, n); l_add(1, r_rise ? " FELL, AND ROSE AGAIN!" : " FELL."); }
      l_push(pen_of(who ^ 1));
      if (!ALIVE(i)) continue;
    }
    if ((TRAITS(i) & TR_H) && un[i].hp < un[i].mx) {
      un[i].hp++;
      if (!TOLD(i)) { TOLD(i) = 1; l_clear(); l_add(0, sname(i)); l_add(0, " IS HEALING ITS WOUNDS."); l_push(pen_of(who)); }
    }
    if (TRAITS(i) & TR_M) {            /* a place of healing tends the worst wounded */
      u8 w = NONE, wl = 0;
      for (j = 0; j < 6; j++) if (ALIVE(b + j) && un[b + j].mx - un[b + j].hp > wl) { wl = un[b + j].mx - un[b + j].hp; w = b + j; }
      if (w != NONE) {
        un[w].hp += tune_mend > wl ? wl : tune_mend;
        if (!TOLD(i)) {
          TOLD(i) = 1; l_clear(); l_add(0, sname(i)); l_add(0, " TENDED ");
          if (w == i) l_add(0, "ITS OWN WOUNDS"); else l_add(0, sname(w));
          l_add(0, "."); l_push(pen_of(who));
        }
      }
      if (!tune_mend1) for (j = 0; j < 6; j++) if (ALIVE(b + j) && un[b + j].hp < un[b + j].mx) un[b + j].hp++;
    }
    if (TRAITS(i) & TR_W) {
      u8 shots = 1;                       /* two shots a turn left the other side no answer */
      while (shots--) {
        u8 t, best = NONE; i16 bv = -1, v;
        for (t = BASE(who ^ 1); t < BASE(who ^ 1) + 6; t++) if (ALIVE(t)) { v = dmg_value(t, 2); if (v > bv) { bv = v; best = t; } }
        if (best == NONE) break;
        cur_dk[0] = cur_dk[1] = 0;
        cur_dk[who] = 20; cur_die[who] = rnd(20) + 1;
        shot(i, best, cur_die[who], " LOOSED ARROWS AT ");
      }
    }
  }
  cur_dk[0] = cur_dk[1] = 0;
}

/* ================================================================ the opponent */
static i16 melee_value(u8 a, u8 t) {
  u8 da, dd, s = eff_str(a) + ((TRAITS(a) & TR_C) && !un[a].charged && !(TRAITS(t) & TR_G) ? 2 : 0) + (rivals_(a, t) ? 2 : 0), d = eff_str(t);
  i16 sum = 0, lv = 0;
  u8 ld = 0;                          /* few different wounds come up: weigh each once */
  if (TRAITS(t) & TR_G) d += tune_guard;
  if (GROUP(t) == G_BUILD) d++;
  for (da = 1; da <= 6; da++) for (dd = 1; dd <= 6; dd++) {
    u8 dmg;
    if (dd == 6 && da != 6) { if (un[a].hp == 1) sum -= worth(a); continue; }
    dmg = blow(a, da + s + 1, dd + d, da);
    if ((TRAITS(a) & TR_B) && GROUP(t) == G_BEAST && dmg) dmg += 2;
    if ((TRAITS(a) & TR_S) && GROUP(t) == G_BUILD && dmg) dmg += 2;
    if (dmg != ld) { ld = dmg; lv = dmg_value(t, dmg); }
    if (dmg) sum += lv;
  }
  sum /= 36;
  if (TRAITS(a) & TR_TWICE) sum += sum >> 1;
  return sum;
}
static i16 shot_value(u8 a, u8 t) {
  u8 d; i16 sum = 0, plus = (eff_str(a) >= 7) + ((TRAITS(t) & TR_F) != 0) + rivals_(a, t);
  for (d = 6; d <= 20; d++) sum += dmg_value(t, SHOT[d] + plus);
  return sum / 20;
}
static i16 card_value(u8 s, u8 k) {          /* placing hand card k */
  const Held *h = &hand[HBASE(s) + k];
  u8 c = h->card, g = CARD_GROUP(c);
  const u8 *e = card_e[c];
  i16 v;
  if (free_place(s, 0) == NONE) return -1000;
  v = (held_str(h) * 3 + held_hp(h) * 2) / 2;
  if (g != G_MAGE) {
    i16 ev = effect_value(e[0], e[1], s, NONE) + effect_value(e[2], e[3], s, NONE);
    if (units_of(s) > 4 && (e[0] == E_CONVERT || e[0] == E_SUMMON || e[0] == E_REVIVE)) ev = 0;   /* it would take the last place itself */
    v += ev;
    if (e[0] && ev <= 0) v -= tune_waste;      /* its gift would come to nothing now: better kept for later */
  }
  if (units_of(s) < 2) v += 15;
  v += (i16)(6 - units_of(s)) * tune_dep;     /* an empty field is a weakness: filling it is worth something */
  if (g == G_HERO) {
    u8 j, guards = 0;
    for (j = 0; j < 6; j++) if (ALIVE(BASE(s) + j) && !IS_HERO(BASE(s) + j)) guards++;
    if (heroes_left(s) == 1 && guards < 2) v -= tune_hold;
  }
  if (g == G_MAGE) v += card_uses[c] * 4;
  if (!wants_back(c) && (g != G_BUILD || (card_traits[c] & TR_G))) {   /* it can stand before a hero left open */
    u8 j, b = BASE(s);
    for (j = 0; j < 3; j++) if (!ALIVE(b + j) && ALIVE(b + j + 3) && IS_HERO(b + j + 3)) { v += tune_cover; break; }
  }
  return v;
}
static i16 ai_best;
static void consider(u8 kind, u8 src, u8 tgt, i16 v) {
  v += rnd(4);
  if (autoplay == 2 && who == YOU) v = rnd(100);     /* test harness: a player who picks at random */
  if (v > ai_best) { ai_best = v; act_kind = kind; act_src = src; act_tgt = tgt; }
}
/* Shared by the cursor and the turn check. A blocked spell is not an action. */
static const char *blocked_spell(u8 i) {
  const u8 *e = card_e[un[i].card];
  u8 s = SIDE(i);
  if (e[0] == E_HEAL || e[0] == E_HEALALL)
    return any_legal(E_HEAL, s) ? 0 : ": NO ALLY IS WOUNDED.";
  if (e[0] == E_REVIVE && !(e[2] == E_HEALALL && any_legal(E_HEAL,s))) {
    if (!gn[s]) return ": NONE HAVE FALLEN.";
    if (free_place(s, 0) == NONE) return ": THE FIELD IS FULL.";
  }
  return 0;
}
static void ai_choose(void) {
  u8 k, t, s = who, hb = HBASE(s);
  i16 v;
  ai_best = -1; act_kind = A_NONE;
  strengths(); thinking = 1;
  for (k = 0; k < 12; k++) if (ALIVE(k)) ew[k] = worth(k);
  thinking = 2;
  for (k = 0; k < NHAND; k++) {
    u8 c = hand[hb + k].card;
    if (c == NONE) continue;
    if (CARD_GROUP(c) == G_FAVOR) {
      const u8 *e = card_e[c];
      v = effect_value(e[0], e[1], s, NONE);
      t = best_t;
      v += effect_value(e[2], e[3], s, NONE);
      consider(A_FAVOR, k, t, v - 12);       /* a favor is spent once: keep it for a good moment */
    } else if (leaderless(s) && CARD_GROUP(c) != G_HERO) continue;
    else if (free_place(s, 0) != NONE) consider(A_DEPLOY, k, NONE, card_value(s, k) + (leaderless(s) ? 500 : 0));
    else if (CARD_GROUP(c) == G_HERO) {    /* full field: the hero replaces the least worthy ally */
      u8 w = NONE; i16 wv = 32000;
      for (t = BASE(s); t < BASE(s) + 6; t++) if (ALIVE(t) && !IS_HERO(t) && worth(t) < wv) { wv = worth(t); w = t; }
      if (w != NONE) consider(A_DEPLOY, k, w, 30 - wv / 4 + (leaderless(s) ? 500 : 0));
    }
    else if (can_join(c)) for (t = BASE(s); t < BASE(s) + 6; t++)
      if (joinable(t))
        consider(A_REINF, k, t, worth(t) / 6 + 3);
  }
  if (cnt_hand(s) < NHAND && deck_n[s]) consider(A_DRAW, NONE, NONE, (i16)tune_drawv - cnt_hand(s) * 2 + (seeking(s) ? 1000 : 0));
  for (k = 0; k < 6; k++) {
    u8 a = BASE(s) + k;
    if (!can_act(a)) continue;
    if (casts(a)) {
      const u8 *e = card_e[un[a].card];
      if (blocked_spell(a)) continue;
      v = effect_value(e[0], e[1], s, a) * 3 / 4;
      t = best_t;
      v += effect_value(e[2], e[3], s, a) * 3 / 4;
      consider(A_CAST, a, t, v);
      continue;
    }
    {
      u8 b = BASE(s), top = 0, busy = 0, bite;
      for (t = BASE(s ^ 1); t < BASE(s ^ 1) + 6; t++) {
        if (reach(a, t)) { busy = 1; consider(A_ATTACK, a, t, shoots(a) ? shot_value(a, t) : melee_value(a, t)); }
        if (ALIVE(t) && GROUP(t) != G_BUILD && es[t] > top) top = es[t];
      }
      bite = (top + 1) / 2 + 1;              /* the worst blow he can expect */
      if (a - b < 3) {                       /* a hero who may not outlive it goes behind someone else */
        if (IS_HERO(a) && un[a].hp <= bite) for (t = b + 3; t < b + 6; t++)
          if (movable(a, t) && (t == a + 3 ? ALIVE(t) && !IS_HERO(t) && GROUP(t) != G_MAGE : screens(t - 3))) consider(A_ATTACK, a, t, ew[a] / 6);
      } else if (!busy && un[a].hp > bite && es[a] >= top)      /* penned in, and a match for them: out he comes */
        for (t = b; t < b + 3; t++) if (movable(a, t)) consider(A_ATTACK, a, t, 3 + es[a] - (ALIVE(t) ? 2 : 0));
    }
  }
  /* Only when otherwise passing: step out from behind an immobile wall. */
  if (act_kind == A_NONE) for (k = BASE(s)+3; k < BASE(s)+6; k++) {
    if (!can_act(k) || casts(k) || can_strike(k) || GROUP(k-3) != G_BUILD) continue;
    t = free_place(s,0);
    act_kind = A_ATTACK; act_src = k; act_tgt = t < BASE(s)+3 ? t : k-3;
    break;
  }
  thinking = 0;
}

/* ================================================================ turn flow */
static void begin_action(void);
static void aim(void);
static void game_over(u8 why);

static void end_turn(void) {
  u8 k, b = BASE(who);
  for (k = 0; k < 6; k++) if (ALIVE(b + k) && un[b + k].stun) un[b + k].stun--;
  who ^= 1;
  if (who == starter) {
    if (round_no < 250) round_no++;
    if (autoplay && round_no > TESTCAP) { game_over(3); return; }
    if (!tune_draw && cnt_hand(YOU) <= 2 && cnt_hand(FOE) <= 2) {
      draw_one(YOU); draw_one(FOE);
      say("FRESH CARDS CAME TO BOTH HANDS.", "", PEN_TXT);
    }
  }
  phase = P_BEGIN;
}
static u8 check_over(void) {
  u8 y = heroes_left(YOU), f = heroes_left(FOE);
  if (y && f) return 0;
  game_over(!y && !f ? 2 : !f ? 0 : 1);
  return 1;
}
static void compact(void) {        /* close the gaps in both hands: the deck always sits after the last card */
  u8 s0, k, n;
  for (s0 = 0; s0 < 2; s0++) {
    Held *h = &hand[HBASE(s0)];
    for (k = n = 0; k < NHAND; k++) if (h[k].card != NONE) { if (n != k) { h[n] = h[k]; h[k].card = NONE; } n++; }
  }
}
static void finish(void) {
  compact();
  if (check_over()) return;
  if (extra) { extra--; after = P_CHOOSE; phase = P_SHOW; return; }
  after = P_BEGIN;
  phase = P_SHOW;
  end_turn();
  phase = P_SHOW;
}

static void deploy(u8 k) {
  Held *h = &hand[HBASE(who) + k];
  u8 c = h->card, g = CARD_GROUP(c), i = put_unit(who, c, held_str(h), held_hp(h));
  if (i == NONE) return;
  h->card = NONE;
  sfx(SF_PLACE);
  say(card_name[c], g == G_BUILD ? "ROSE OVER THE FIELD." : i - BASE(who) >= 3 ? "TOOK A PLACE IN THE REAR." :
      g == G_HERO ? "STEPPED INTO THE FRONT LINE." : g == G_BEAST ? "PROWLED INTO THE FRONT LINE." : "MARCHED INTO THE FRONT LINE.",
      pen_of(who));
  act_src = i;
  if (g == G_MAGE) {                  /* a school still standing teaches a caster who arrives later */
    u8 k2;
    for (k2 = BASE(who); k2 < BASE(who) + 6; k2++) {
      if (k2 == i || !ALIVE(k2)) continue;
      const u8 *e = card_e[un[k2].card];
      u8 n = e[0] == E_LORE ? e[1] : e[2] == E_LORE ? e[3] : 0;
      if (!n) continue;
      un[i].uses += n;
      l_clear(); l_add(0, sname(i)); l_add(0, " STUDIED AT "); l_add(0, sname(k2)); l_add(0, "."); l_push(pen_of(who));
    }
  }
  {                                   /* kinship, told once when it starts */
    u8 j = kin_of(i), k;
    if (j != NONE && !IS_HERO(i)) { l_clear(); l_add(0, sname(i)); l_add(0, " RALLIED TO "); l_add(0, sname(j)); l_add(0, "."); l_push(pen_of(who)); }
    else if (j != NONE) { l_clear(); l_add(0, sname(i)); l_add(0, " STANDS ON HOME GROUND."); l_push(pen_of(who)); }
    else for (k = BASE(who); k < BASE(who) + 6; k++)
      if (k != i && ALIVE(k) && kin_of(k) == i) {
        l_clear(); l_add(0, sname(k)); l_add(0, IS_HERO(k) ? " STANDS ON HOME GROUND." : " RALLIED TO "); if (!IS_HERO(k)) { l_add(0, sname(i)); l_add(0, "."); }
        l_push(pen_of(who)); break;
      }
  }
}

/* the chosen action, with its target (or NONE) */
static void do_action(void) {
  u8 c;
  switch (act_kind) {
  case A_DEPLOY:
    c = hand[HBASE(who) + act_src].card;
    place_at = act_tgt != NONE ? act_tgt : good_place(who, c);
    act_tgt = NONE;
    if (place_at < 12 && ALIVE(place_at)) {      /* a hero takes this ally's place; the ally leaves the field */
      say(card_name[un[place_at].card], "STEPPED ASIDE.", pen_of(who));
      un[place_at].card = NONE;
    }
    deploy(act_src);
    if (CARD_GROUP(c) == G_MAGE) { finish(); return; }     /* casters keep their spells for later */
    if (card_target_eff(c) && who == YOU && !autoplay && !watch && any_legal(card_target_eff(c), who)) {
      tg_mode = TG_EFFECT; tg_eff = card_target_eff(c);
      phase = P_TARGET; aim();
      return;
    }
    apply_card(c, NONE, act_src, 0, card_short[c]);
    finish();
    return;
  case A_FAVOR: {
    Held *h = &hand[HBASE(who) + act_src];
    c = h->card;
    h->card = NONE;
    l_clear(); l_add(0, "THE "); l_add(0, card_name[c]); l_add(0, "!");
    l_push(pen_of(who));
    apply_card(c, act_tgt, NONE, 0, card_short[c]);
    finish();
    return;
  }
  case A_ATTACK:
    if (SIDE(act_tgt) == who) {
      u8 a = act_src, t = act_tgt;
      static Unit x;
      if (a == t) break;
      l_clear(); l_add(0, sname(a));
      if (ALIVE(t)) { l_add(0, " CHANGED PLACES"); l_add(1, "WITH "); l_add(1, sname(t)); l_add(1, "."); }
      else l_add(0, t - BASE(who) < 3 ? " STEPPED INTO THE FRONT LINE." : " FELL BACK TO THE REAR.");
      x = un[a]; un[a] = un[t]; un[t] = x;
      un[t].fresh = 1;
      fell[a] = LEFT; fell[t] = CAME;
      l_push(pen_of(who));
      finish();
      return;
    }
    if (shoots(act_src)) start_roll(who == YOU ? 20 : 0, who == FOE ? 20 : 0);
    else start_roll(6, 6);
    return;
  case A_CAST:
    start_roll(who == YOU ? 20 : 0, who == FOE ? 20 : 0);
    return;
  case A_DRAW: {
    u8 seek = seeking(who);
    draw_one(who);
    if (seek) {                       /* the reserve leader answers */
      u8 k, c = NONE;
      for (k = 0; k < NHAND; k++) { u8 h = hand[HBASE(who) + k].card; if (h != NONE && CARD_GROUP(h) == G_HERO) c = h; }
      if (c != NONE) say(card_name[c], "ANSWERED THE CALL TO LEAD.", pen_of(who));
    } else say(who == YOU ? "YOU DREW A CARD." : "STRATEGOS DREW A CARD.", "", pen_of(who));
  }
    sfx(SF_PLACE);
    finish();
    return;
  case A_REINF: {
    Held *h = &hand[HBASE(who) + act_src];
    u8 t = act_tgt;
    c = h->card; h->card = NONE;
    if (un[t].mx < 14) { un[t].mx += 2; un[t].hp += 2; } else if (un[t].hp < un[t].mx) un[t].hp++;   /* more bodies, not a full mend */
    if (un[t].str < 15) un[t].str++;
    JOINED(t)++;
    sfx(SF_PLACE);
    l_clear(); l_add(0, card_short[c]); l_add(0, " JOINED "); l_add(0, sname(t)); l_add(0, ".");
    l_add(1, sname(t)); l_add(1, " GREW IN NUMBERS.");
    l_push(pen_of(who));
    finish();
    return;
  }
  }
  say(who == YOU ? "YOU HELD YOUR GROUND." : "STRATEGOS HELD HIS GROUND.", "", pen_of(who));
  finish();
}

static void game_over(u8 why) {
  u8 res = why;
  if (why == 3) {                      /* test harness cap: heroes standing, then strength left */
    u8 y = 0, f = 0, k0;                /* heroes on the field: one kept back in hand does not count */
    for (k0 = 0; k0 < 6; k0++) { if (ALIVE(k0) && IS_HERO(k0)) y++; if (ALIVE(6 + k0) && IS_HERO(6 + k0)) f++; }
    if (y == f) {
      u8 k; u16 hy = 0, hf = 0;
      for (k = 0; k < 6; k++) { if (ALIVE(k)) hy += un[k].hp; if (ALIVE(6 + k)) hf += un[6 + k].hp; }
      res = hy > hf ? 0 : hf > hy ? 1 : 2;
    } else res = y > f ? 0 : 1;
  }
  if (why == 3) limit_hits++;
  if (!watch) stats[res < 2 && autoplay == 1 ? res ^ starter : res]++;     /* the harness counts wins of whoever moved first */
  if (!watch) stats[3] += round_no;
  l_clear();
  l_add(0, res == 0 ? "THE LAST ENEMY HERO HAS FALLEN." : res == 1 ? "YOUR LAST HERO HAS FALLEN." : "NO HERO IS LEFT STANDING.");
  if (!watch) {                         /* a battle only watched is not on your record */
    l_add(1, "BATTLES WON "); l_num(1, stats[0] > 99 ? 99 : (u8)stats[0]);
    l_add(1, ", LOST "); l_num(1, stats[1] > 99 ? 99 : (u8)stats[1]);
  } else l_add(1, "SPACE TO RETURN");
  over = res + 1;
  cur_die[0] = cur_die[1] = 0; cur_dk[0] = cur_dk[1] = 0;     /* the dice leave the table */
  l_push(res == 1 ? PEN_FOE : PEN_YOU);
  after = P_OVER;
  phase = P_SHOW;
}

/* ================================================================ the player's cursor */
/* rows: 0 their back, 1 their front, 2 your front, 3 your back, 4 your hand */
static u8 deck_slot(void) {           /* the first empty hand place shows the deck */
  u8 k;
  if (!deck_n[YOU]) return NONE;
  for (k = 0; k < NHAND; k++) if (hand[k].card == NONE) return k;
  return NONE;
}
static u8 item(u8 r, u8 c) {          /* unit index (0..11), 16 + hand slot, DECK, or NONE */
  if (r == 4) return c >= NHAND ? NONE : hand[c].card != NONE ? 16 + c : c == deck_slot() && phase != P_KEEP ? DECK : NONE;
  if (c > 2) return NONE;
  {
    static const u8 RB[4] = {9, 6, 0, 3};
    u8 i = RB[r] + c;
    if (ALIVE(i)) return i;
    return phase == P_TARGET && (act_kind == A_DEPLOY || act_kind == A_ATTACK) && tg_mode == TG_ACT && SIDE(i) == YOU ? i : NONE;
  }
}
static u8 tg_ok(u8 it) {
  if (it == NONE || it >= 16) return phase != P_TARGET && it != NONE;
  if (phase != P_TARGET) return 1;
  if (tg_mode == TG_ACT && act_kind == A_ATTACK) return reach(act_src, it) || movable(act_src, it);
  if (act_kind == A_REINF) return SIDE(it) == YOU && joinable(it);
  if (act_kind == A_DEPLOY && tg_mode == TG_ACT) return SIDE(it) == YOU && (!ALIVE(it) || (free_place(YOU, 0) == NONE && !IS_HERO(it)));
  return legal(tg_eff, YOU, it);
}
static u8 ok_at(u8 r, u8 c) { return tg_ok(item(r, c)); }
static u8 row_try(u8 r) {             /* nearest valid place to the cursor's in group r, or NONE */
  u8 c, best = NONE, bd = 99;
  for (c = 0; c < (r == 4 ? NHAND : 3); c++) if (ok_at(r, c)) {
    u8 d = c > cur_c ? c - cur_c : cur_c - c;
    if (d < bd) { bd = d; best = c; }
  }
  return best;
}
static void cursor_fix(void) {
  u8 r, c;
  if (ok_at(cur_r, cur_c)) return;
  c = row_try(cur_r);
  if (c != NONE) { cur_c = c; return; }
  for (r = 0; r < 5; r++) { u8 rr = phase == P_TARGET ? r : 4 - r; c = row_try(rr); if (c != NONE) { cur_r = rr; cur_c = c; return; } }
}
static void aim(void) {            /* entering target choice: start on the foes' front (or your own line) */
  cur_r = act_kind == A_REINF || act_kind == A_DEPLOY || (act_kind != A_ATTACK && targets_ally(tg_eff)) ? 2 : 1;
  cur_c = 1;
  if ((act_kind == A_ATTACK || act_kind == A_CAST) && act_src < 12) {   /* the foe straight across first */
    cur_c = (act_src - BASE(who)) % 3;
    if (cur_r == 1 && !ok_at(1, cur_c) && ok_at(0, cur_c)) cur_r = 0;
  }
  cursor_fix();
  info_dirty = 1;
}
/* to the nearest card that way on the screen (in units of 4 pixels); straying sideways counts double */
static u8 px(u8 r, u8 c) { static const u8 CX[4] = {74, 63, 17, 6}; return r == 4 ? 18 + c * 11 : CX[r]; }
static u8 py(u8 r, u8 c) { return r == 4 ? 40 : 5 + c * 12; }
static void cursor_move(i8 dr, i8 dc) {
  u8 r, c, br = NONE, bc = 0, x = px(cur_r, cur_c), y = py(cur_r, cur_c);
  u16 bd = 999;
  for (r = 0; r < 5; r++) {
    if (dc && (r == 4) != (cur_r == 4)) continue;      /* left and right stay in the hand, or on the field */
    if (dr && r < 4 && cur_r < 4 && (r < 2) != (cur_r < 2)) continue;      /* up and down stay with one army */
    for (c = 0; c < (r == 4 ? NHAND : 3); c++) {
      i8 a = (i8)(px(r, c) - x), b = (i8)(py(r, c) - y), t;
      if (dr) { t = a; a = b; b = t; }
      if (dr + dc < 0) a = -a;
      if (a <= 0 || !ok_at(r, c)) continue;
      if (b < 0) b = -b;
      { u16 d = (u16)(u8)a + ((u16)(u8)b << 1); if (r < 2 && cur_r == 4) d += 300; if (d < bd) { bd = d; br = r; bc = c; } }
    }
  }
  if (br == NONE) return;
  cur_r = br; cur_c = bc; sfx(SF_MOVE); info_dirty = 1;
}
static void set_line(u8 r, const char *s, u8 pen) { strcpy(view.line[r], s); view.lcol[r] = pen; }
static void show_info(void) {
  u8 it = item(cur_r, cur_c);
  info_dirty = 0;
  if (it == NONE) return;
  l_clear();
  if (it == DECK) {
    l_clear(); l_add(0, "THE DECK: "); l_num(0, deck_n[YOU]); l_add(0, deck_n[YOU] == 1 ? " CARD, " : " CARDS, ");
    l_num(0, deck_h[YOU]); l_add(0, deck_h[YOU] == 1 ? " HERO" : " HEROES");
    set_line(0, lb[0], PEN_YOU);
    set_line(1, "DRAW A CARD. IT TAKES YOUR TURN.", PEN_TXT);
    return;
  }
  if (it >= 16) {
    const Held *h = &hand[it - 16];
    l_add(0, h->weak && strlen(card_name[h->card]) > 30 ? card_short[h->card] : card_name[h->card]);
    if (h->weak && CARD_GROUP(h->card) != G_FAVOR) l_add(0, ", WEAKENED");
    set_line(0, lb[0], PEN_YOU);
    set_line(1, card_desc[h->card], PEN_TXT);
    return;
  }
  if (phase == P_TARGET && act_kind == A_DEPLOY && tg_mode == TG_ACT) {
    set_line(0, card_name[hand[act_src].card], PEN_YOU);
    if (ALIVE(it)) { l_clear(); l_add(1, "IN PLACE OF "); l_add(1, sname(it)); l_add(1, "?"); set_line(1, lb[1], PEN_TXT); }
    else set_line(1, it - BASE(YOU) >= 3 ? "IN THE REAR?" : "IN THE FRONT LINE?", PEN_TXT);
    return;
  }
  if (phase == P_TARGET && act_kind == A_ATTACK && tg_mode == TG_ACT && SIDE(it) == YOU) {
    set_line(0, card_name[un[act_src].card], PEN_YOU);
    if (it == act_src) l_add(1, "HOLD YOUR GROUND?");
    else if (ALIVE(it)) { l_add(1, "CHANGE PLACES WITH "); l_add(1, sname(it)); l_add(1, "?"); }
    else l_add(1, it < 3 ? "STEP INTO THE FRONT LINE?" : "FALL BACK TO THE REAR?");
    set_line(1, lb[1], PEN_TXT);
    return;
  }
  if (phase == P_TARGET) {
    l_add(0, card_name[un[it].card]);
    set_line(0, lb[0], SIDE(it) == YOU ? PEN_YOU : PEN_FOE);
    l_clear();
    if (tg_mode == TG_ACT && act_kind == A_ATTACK) { l_add(1, "ATTACK WITH "); l_add(1, sname(act_src)); l_add(1, "?"); }
    else if (act_kind == A_REINF) { l_add(1, "REINFORCE WITH "); l_add(1, card_short[hand[act_src].card]); l_add(1, "?"); }
    else if (tg_mode == TG_ACT && act_kind == A_FAVOR) { l_add(1, "INVOKE "); l_add(1, card_short[hand[act_src].card]); l_add(1, " HERE?"); }
    else if (tg_mode == TG_ACT) { l_add(1, "CAST "); l_add(1, sname(act_src)); l_add(1, " HERE?"); }
    else { l_add(1, sname(act_src)); l_add(1, ": CHOOSE A TARGET"); }
    set_line(1, lb[1], PEN_TXT);
    return;
  }
  l_add(0, (un[it].stun || un[it].poison || un[it].shield) && strlen(card_name[un[it].card]) > 30 ? sname(it) : card_name[un[it].card]);
  if (un[it].stun) l_add(0, ", STUNNED");
  else if (un[it].poison) l_add(0, ", POISONED");
  else if (un[it].shield) l_add(0, ", SHIELDED");
  set_line(0, lb[0], SIDE(it) == YOU ? PEN_YOU : PEN_FOE);
  if (GROUP(it) == G_MAGE) {
    if (!un[it].uses) { set_line(1, "NO SPELLS LEFT. CAN FIGHT.", PEN_TXT); return; }
    const char *p = strchr(card_desc[un[it].card], ':');
    l_num(1, un[it].uses); l_add(1, "X"); l_add(1, p ? p : "");
    set_line(1, lb[1], PEN_TXT);
  } else set_line(1, card_desc[un[it].card], PEN_TXT);
}

static u8 k_up(void) { return kedge(0, 1) || kedge(9, 1) || kedge(8, 8); }
static u8 k_down(void) { return kedge(0, 4) || kedge(9, 2) || kedge(8, 32); }
static u8 k_left(void) { return kedge(1, 1) || kedge(9, 4) || kedge(4, 4); }
static u8 k_right(void) { return kedge(0, 2) || kedge(9, 8) || kedge(3, 8); }
static u8 k_fire(void) { return kedge(5, 128) || kedge(9, 16) || kedge(1, 2) || kedge(2, 4) || kedge(0, 64); }
/* a plain one-button stick arrives as the CPC's fire 2 (bit 4), so that one acts and the other goes back */
static u8 k_back(void) { return kedge(8, 4) || kedge(9, 32); }
static u8 k_any(void) { return k_fire() || k_back() || k_up() || k_down() || k_left() || k_right(); }

static u8 any_action(u8 s) {
  u8 k;
  for (k = 0; k < NHAND; k++) {
    u8 c = hand[HBASE(s) + k].card;
    if (c == NONE) continue;
    if (CARD_GROUP(c) == G_FAVOR || (CARD_GROUP(c) == G_HERO && field_heroes(s) < 6) || free_place(s, 0) != NONE) return 1;
    if (can_join(c)) { u8 t; for (t = BASE(s); t < BASE(s) + 6; t++) if (joinable(t)) return 1; }
  }
  if (cnt_hand(s) < NHAND && deck_n[s]) return 1;     /* the deck */
  for (k = 0; k < 6; k++) {
    u8 a = BASE(s) + k;
    if (can_act(a) && (!casts(a) || !blocked_spell(a))) return 1;
  }
  return 0;
}

static void refuse(const char *who_, const char *why) {   /* say why not, in the info line */
  l_clear(); l_add(1, who_); l_add(1, why);
  set_line(1, lb[1], PEN_TXT);
  sfx(SF_NOPE);
}
static void player_select(void) {
  u8 it = item(cur_r, cur_c);
  if (it == NONE) return;
  if (leaderless(YOU) && (it < 16 || it == DECK || CARD_GROUP(hand[it - 16].card) != G_HERO)) {
    refuse("", "FIRST BRING A HERO TO THE FIELD."); return;
  }
  if (seeking(YOU) && it != DECK) { refuse("", "DRAW: THE ARMY SEEKS A LEADER."); return; }
  if (it == DECK) { act_kind = A_DRAW; act_src = act_tgt = NONE; do_action(); return; }
  if (it >= 16) {
    u8 k = it - 16, c = hand[k].card, e = card_target_eff(c);
    if (CARD_GROUP(c) == G_FAVOR) {
      act_kind = A_FAVOR; act_src = k; act_tgt = NONE;
      if (e && any_legal(e, YOU)) { tg_mode = TG_ACT; tg_eff = e; phase = P_TARGET; aim(); return; }
      do_action(); return;
    }
    if (free_place(YOU, 0) == NONE && CARD_GROUP(c) == G_HERO) {   /* no room: a hero takes an ally's place */
      if (field_heroes(YOU) == 6) { refuse("", "THE FIELD IS FULL."); return; }
      act_kind = A_DEPLOY; act_src = k; act_tgt = NONE; tg_mode = TG_ACT; phase = P_TARGET; aim(); return;
    }
    if (free_place(YOU, 0) == NONE) {     /* no room: a fighter joins an ally instead */
      u8 t;
      for (t = 0; t < 6; t++) if (joinable(t)) break;
      if (!can_join(c) || t == 6) { refuse("", "THE FIELD IS FULL."); return; }
      act_kind = A_REINF; act_src = k; act_tgt = NONE; tg_mode = TG_ACT; phase = P_TARGET; aim(); return;
    }
    act_kind = A_DEPLOY; act_src = k; act_tgt = NONE;
    {
      u8 t, n = 0, g = good_place(YOU, c);
      for (t = 0; t < 6; t++) if (!ALIVE(t)) n++;
      if (n > 1) {                     /* choose the place; the cursor starts on the best one */
        tg_mode = TG_ACT; phase = P_TARGET;
        cur_r = g < 3 ? 2 : 3; cur_c = g % 3;
        info_dirty = 1;
        return;
      }
    }
    do_action();
    return;
  }
  if (SIDE(it) != YOU) { refuse(sname(it), " FIGHTS FOR STRATEGOS."); return; }
  if (GROUP(it) == G_BUILD) { refuse(sname(it), (TRAITS(it) & TR_W) ? " SHOOTS ON ITS OWN." : " DOES NOT ATTACK."); return; }
  if (un[it].stun) { refuse(sname(it), " IS STUNNED."); return; }
  if (un[it].fresh) { refuse(sname(it), " IS NOT READY YET."); return; }
  act_src = it;
  if (casts(it)) {
    u8 e = card_target_eff(un[it].card);
    const char *why = blocked_spell(it);
    if (why) { refuse(sname(it), why); return; }
    act_kind = A_CAST; act_tgt = NONE;
    if (e && any_legal(e, YOU)) { tg_mode = TG_ACT; tg_eff = e; phase = P_TARGET; aim(); return; }
    do_action(); return;
  }
  act_kind = A_ATTACK;
  tg_mode = TG_ACT; phase = P_TARGET; aim();
}

/* ================================================================ the view */
static void show(void) {
  u8 i, k;
  static const u8 VI[12] = {6, 7, 8, 9, 10, 11, 3, 4, 5, 0, 1, 2};   /* unit -> view place */
  if (phase != P_SHOW) { snap(disp); memset(fl_t, 0, sizeof fl_t); }
  else for (i = 0; i < 12; i++) if (fl_t[i] && !--fl_t[i]) {
    disp[i] = goal[i];
    if (goal[i].fl & CAME) { goal[i].fl = 0; fl_t[i] = 30; }
  }
  for (i = 0; i < 12; i++) {
    const Snap *u = &disp[i];
    VSlot *v = &view.slot[VI[i]];
    if (u->card == NONE) { v->grp = NONE; v->flags = 0; continue; }
    v->grp = CARD_GROUP(u->card);
    v->str = u->str; v->hp = u->hp; v->mx = u->mx;
    v->flags = (v->grp == G_HERO ? VF_HERO : 0) | (u->fl & (VF_SHIELD | VF_STUN)) | (fl_t[i] & 4 ? VF_HURT : 0);
    memcpy(v->name, card_short[u->card], 10);
    v->pad = 0;
  }
  /* rings: the cursor on the field, the one acting and its target */
  if (phase == P_CHOOSE || phase == P_TARGET) {
    if (!autoplay && !watch && who == YOU) { u8 it = item(cur_r, cur_c); if (it < 12) view.slot[VI[it]].flags |= VF_MARK; }
    if (phase == P_TARGET && (act_kind == A_ATTACK || act_kind == A_CAST || tg_mode == TG_EFFECT) && act_src < 12) view.slot[VI[act_src]].flags |= VF_MARK;
  }
  if (phase == P_ROLL) {
    if (act_src < 12 && ALIVE(act_src)) view.slot[VI[act_src]].flags |= VF_MARK;
    if (act_tgt < 12 && ALIVE(act_tgt)) view.slot[VI[act_tgt]].flags |= VF_MARK;
  }
  for (k = 0; k < NHAND; k++) {
    const Held *h = &hand[k];
    VCard *c = &view.hand[k];
    if (h->card == NONE) {
      c->grp = NONE; c->str = c->hp = c->flags = c->name[0] = 0;
      if (k == deck_slot() && phase != P_DEAL && phase != P_KEEP) { c->grp = G_UNIT; c->flags = VF_BACK; c->str = deck_n[YOU]; }
    }
    else {
      c->grp = CARD_GROUP(h->card);
      c->str = c->grp == G_FAVOR ? 0 : held_str(h);
      c->hp = c->grp == G_FAVOR ? 0 : held_hp(h);
      c->flags = h->weak ? VF_WEAK : 0;
      memcpy(c->name, card_short[h->card], 10);
    }
    view.ehand[k] = hand[5 + k].card == NONE ? NONE : CARD_GROUP(hand[5 + k].card);
    if (phase == P_DEAL) {              /* card k shows its back at 8k frames and its face 6 later */
      u8 t = (u8)(k << 3) + 1;
      if (deal_t < t) { c->grp = NONE; view.ehand[k] = NONE; }
      else if (deal_t < t + 6) { c->flags = VF_BACK; c->str = 0; view.ehand[k] = NONE; }
    }
  }
  view.sel = (phase == P_CHOOSE || (phase == P_TARGET && tg_mode == TG_ACT && (act_kind == A_FAVOR || act_kind == A_REINF || act_kind == A_DEPLOY))) && who == YOU && !autoplay && !watch
             ? (phase == P_TARGET ? act_src : cur_r == 4 ? cur_c : NONE) : NONE;
  view.edeck = phase == P_DEAL ? 0 : deck_n[FOE];
  view.round = phase == P_DEAL ? 0xFF : phase == P_KEEP ? 0 : round_no > 99 ? 99 : round_no;
  if (phase == P_KEEP) view.sel = cur_c;
}

/* ================================================================ entry points */
static void redeal(u8 s);
static void opening(void) {             /* after the hands are settled: who redrew, who moves first */
  if (mulled) say("YOU DREW A NEW HAND.", "", PEN_YOU);
  if (foe_mulled) say("STRATEGOS DREW A NEW HAND.", "", PEN_FOE);
  say(starter == YOU ? "YOU MOVE FIRST." : "STRATEGOS MOVES FIRST.", "LOSE ALL YOUR HEROES AND YOU LOSE.", pen_of(starter));
  after = P_BEGIN; phase = P_SHOW;
}
static u8 poor_hand(u8 s);
void logic_new_game(void) {
  u8 k;
  for (k = 0; k < 12; k++) un[k].card = NONE;
  for (k = 0; k < 10; k++) hand[k].card = NONE;
  gn[0] = gn[1] = 0; drew_told = 0;
  for (k = 0; k < NSEQ; k++) seq[k] = rnd(20) + 1;
  nd[0] = nd[1] = 0;
  deal(YOU); deal(FOE);
  starter ^= 1;                      /* the first move alternates from game to game */
  deck_n[0] = deck_n[1] = tune_deck; deck_h[0] = deck_h[1] = tune_deckh;
  if (tune_first) for (k = NHAND; k-- > 0;) if (hand[HBASE(starter) + k].card != NONE && CARD_GROUP(hand[HBASE(starter) + k].card) != G_HERO) { hand[HBASE(starter) + k].card = NONE; break; }
  round_no = 1; who = starter; extra = 0; skip[0] = skip[1] = 0; over = 0;
  nq_n = nq_h = 0; r_again = 0; timer = 0; view.big = 0;
  cur_dk[0] = cur_dk[1] = 0;
  view.dk[0] = view.dk[1] = 0;
  cur_r = 4; cur_c = 0;
  set_line(0, "", PEN_TXT); set_line(1, "", PEN_TXT);
  mulled = 0; deal_t = 0; beat = 0;
  foe_mulled = poor_hand(FOE);
  if (foe_mulled) redeal(FOE);
  if ((autoplay || watch) && poor_hand(YOU)) { redeal(YOU); mulled = watch; }
  compact();
  phase = autoplay ? P_BEGIN : P_DEAL;
  show();
}
/* A new hand from fresh rolls costs a card: four instead of five. Strategos judges his own hand
 * the same way and redraws when it is poor, so the choice is no edge for either side. */
static void redeal(u8 s) {
  u8 k, t = tune_fair;
  for (k = 0; k < NHAND; k++) hand[HBASE(s) + k].card = NONE;
  tune_fair = 0; deal(s); tune_fair = t;
  for (k = NHAND; k-- > 0;) if (CARD_GROUP(hand[HBASE(s) + k].card) != G_HERO) { hand[HBASE(s) + k].card = NONE; break; }
}
static u8 poor_hand(u8 s) {
  u8 k; u16 v = 0;
  for (k = 0; k < NHAND; k++) {
    const Held *h = &hand[HBASE(s) + k];
    if (h->card == NONE) continue;
    v += CARD_GROUP(h->card) == G_FAVOR ? 16 : held_str(h) * 2 + held_hp(h);
  }
  return v < tune_mull;
}

static u8 hold;
void logic_frame(void) {
  waitkey = 0;
  if (kedge(7, 16)) sound_on ^= 1;
  if (watch && k_back()) { quit = 1; return; }
  switch (phase) {
  case P_BEGIN:
    if (skip[who]) {
      skip[who] = 0;
      say(who == YOU ? "YOU LOST A TURN." : "STRATEGOS LOST A TURN.", "", pen_of(who));
      after = P_BEGIN; phase = P_SHOW; end_turn(); phase = P_SHOW;
      break;
    }
    if (tune_draw && cnt_hand(who) <= tune_draw && draw_one(who) && who == YOU && !drew_told) {
      drew_told = 1; say("YOUR HAND RAN LOW.", "A NEW CARD CAME TO IT.", PEN_YOU);
    }
    turn_start();
    if (check_over()) break;
    if (leaderless(who) && who == YOU && !autoplay && !watch && round_no > 1) say("NO HERO LEADS YOUR ARMY.", "BRING ONE TO THE FIELD THIS TURN.", PEN_YOU);
    if (seeking(who) && who == YOU && !autoplay && !watch) say("NO HERO LEADS YOUR ARMY.", "DRAW TO FIND ONE.", PEN_YOU);
    after = P_CHOOSE; phase = P_SHOW;
    break;
  case P_SHOW:
    if (timer) {
      timer--;
      { u8 i; for (i = 0; i < 12; i++) if (fl_t[i] && !hold) hold = 1; }     /* nor while a card is still blinking */
      if (hold) hold--;                 /* a key hurries the news on, but never before it can be read */
      else if (k_any() && timer > 6) timer = 6;
      break;
    }
    if (nq_n) {
      u8 h = nq_h;
      set_line(0, nq[h][0], nq_pen[h]); set_line(1, nq[h][1], PEN_TXT);
      view.die[0] = nq_die[h][0]; view.die[1] = nq_die[h][1];
      view.dk[0] = nq_dk[h][0]; view.dk[1] = nq_dk[h][1];
      tell(h);
      nq_h = (nq_h + 1) & (NQ - 1); nq_n--;
      timer = autoplay ? 1 : 34 + (u8)strlen(view.line[0]) + (u8)strlen(view.line[1]);    /* long news stays longer */
      hold = view.dk[0] | view.dk[1] ? 34 : 12;       /* what the dice decided is always readable */
      if (watch) timer += 70;              /* a spectator follows both sides; a key still hurries it */
      else if (nq_pen[h] == PEN_FOE && !autoplay) { timer += 18; hold = 48; }      /* his moves come unasked: more time */
      if (over && !nq_n && !autoplay) { view.big = over; view.dk[0] = view.dk[1] = 0; sfx(over == 2 ? SF_LOSE : SF_WIN); }
      beat = 0;
      break;
    }
    if (!beat && !autoplay && after != P_OVER) { beat = 1; timer = !watch ? 22 : after == P_BEGIN ? 60 : 30; break; }   /* a moment to take in what happened */
    beat = 0;
    view.dk[0] = view.dk[1] = 0;
    phase = after;
    if (phase == P_CHOOSE) {
      if (!any_action(who)) {
        act_kind = A_NONE;
        say(who == YOU ? "YOU HAVE NO MOVE." : "STRATEGOS HAS NO MOVE.", "TURN PASSED.", pen_of(who));
        finish(); break;
      }
      if (who == FOE || autoplay || watch) { ai_choose(); do_action(); break; }
      if (leaderless(YOU)) {            /* start on a card that may be played */
        u8 k;
        for (k = 0; k < NHAND; k++) if (hand[k].card != NONE && CARD_GROUP(hand[k].card) == G_HERO) { cur_r = 4; cur_c = k; break; }
      } else if (seeking(YOU)) { cur_r = 4; cur_c = deck_slot(); }
      cursor_fix(); info_dirty = 0;     /* the last news stays until the cursor moves */
    }
    break;
  case P_CHOOSE:
    if (k_up()) cursor_move(-1, 0);
    if (k_down()) cursor_move(1, 0);
    if (k_left()) cursor_move(0, -1);
    if (k_right()) cursor_move(0, 1);
    if (k_fire()) player_select();
    if (info_dirty && (phase == P_CHOOSE || phase == P_TARGET)) show_info();
    break;
  case P_TARGET:
    if (k_up()) cursor_move(-1, 0);
    if (k_down()) cursor_move(1, 0);
    if (k_left()) cursor_move(0, -1);
    if (k_right()) cursor_move(0, 1);
    if (k_back() && tg_mode == TG_ACT) {
      phase = P_CHOOSE;
      if (act_kind == A_FAVOR || act_kind == A_REINF || act_kind == A_DEPLOY) { cur_r = 4; cur_c = act_src; } else if (act_src < 12) { cur_r = act_src < 3 ? 2 : 3; cur_c = act_src % 3; }
      info_dirty = 1;
    } else if (k_fire()) {
      u8 it = item(cur_r, cur_c);
      if (it < 12 && tg_ok(it)) {
        if (tg_mode == TG_EFFECT) {
          u8 c = un[act_src].card;
          apply_card(c, it, act_src, 0, card_short[c]);
          cur_r = 4; finish();
        } else { act_tgt = it; cur_r = 4; do_action(); }
        if (act_kind == A_REINF) cur_r = 4;
      }
    }
    if (info_dirty && phase == P_TARGET) show_info();
    if (info_dirty && phase == P_CHOOSE) { cursor_fix(); show_info(); }
    break;
  case P_ROLL: {
    u8 k;
    r_spin++;
    for (k = 0; k < 2; k++)          /* tumbling, slower as it settles */
      if (r_kind[k] && !r_stop[k] && (r_spin < 8 || !(r_spin & (r_spin < 14 ? 1 : 3)))) cur_die[k] = rnd(r_kind[k]) + 1;
    view.die[0] = cur_die[0]; view.die[1] = cur_die[1];
    view.dk[0] = r_kind[0]; view.dk[1] = r_kind[1];
    if (r_spin == 1 && !autoplay) {
      l_clear();
      l_add(0, sname(act_src));
      if (act_tgt != NONE) { l_add(0, act_kind == A_CAST ? " AT " : " AGAINST "); l_add(0, sname(act_tgt)); }
      set_line(0, lb[0], pen_of(who)); set_line(1, "", PEN_TXT);
    }
    if (r_wait) r_wait--;
    else if (!r_stop[who]) { r_stop[who] = 1; sfx(SF_MOVE); r_wait = autoplay ? 0 : 5; }   /* the striker's die settles */
    else if (!r_stop[who ^ 1]) { r_stop[who ^ 1] = 1; sfx(SF_MOVE); r_wait = autoplay ? 0 : watch ? 45 : 14; }
    else resolve();                       /* both settled, and a moment to see them */
  } break;
  case P_OVER:
    if (autoplay || k_fire()) quit = 1;
    break;
  case P_DEAL:                          /* the hands are turned over one card at a time */
    deal_t++;
    if ((deal_t & 7) == 0 && deal_t <= 40) sfx(SF_PLACE);
    if (deal_t == 150) { opening(); break; }       /* watching: a moment to see the hands, and no question */
    if (deal_t == 50 && !watch) {
      phase = P_KEEP; cur_r = 4; cur_c = 0;
      set_line(0, "SPACE KEEPS IT", PEN_YOU); set_line(1, "ESC DRAWS A NEW HAND", PEN_TXT);
      if (mulled) opening();
    }
    break;
  case P_KEEP:
    if (k_left()) cursor_move(0, -1);
    if (k_right()) cursor_move(0, 1);
    if (k_fire()) { set_line(0, "", PEN_TXT); set_line(1, "", PEN_TXT); opening(); }
    else if (k_back()) { redeal(YOU); compact(); mulled = 1; deal_t = 0; phase = P_DEAL; set_line(0, "", PEN_TXT); set_line(1, "", PEN_TXT); }
    else if (info_dirty) show_info();
    break;
  }
  /* for the test harness: the game now waits on the player */
  waitkey = phase == P_OVER || phase == P_KEEP || (!autoplay && !watch && who == YOU && (phase == P_CHOOSE || phase == P_TARGET));
  show();
}
