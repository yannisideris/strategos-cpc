/* STRATEGOS - render bank (base block 0 at &0000, configs C1/C3): the back buffer is always at &4000.
 * The screen is a set of widgets (round, 12 field places, middle band, both hands, 2 lines).
 * Each buffer remembers what it shows; a widget is drawn again only when its part of the View changed. */
#include "common.h"
#include "assets.h"

#define SCR ((u8 *)0x4000)
#define LUT ((u8 *)0x3A00)

static View shown[2];

/* ---------------------------------------------------------------- primitives */
static void bmp(u8 x, u8 y, const u8 *src, u8 wb, u8 h, u8 pen) {   /* x in units of 2 px: x2 = x * 2 */
  bl_addr = 0x4000 + row_off[y] + (x >> 1);
  bl_src = src; bl_w = wb; bl_h = h; bl_pen = pen;
  blit();
}
/* x coordinates below are pixels / 2 (0..159) so they fit a byte; all multiples of 2 = 4 px */
#define X(px) ((u8)((px) >> 1))
static void clear(u8 x, u8 y, u8 wb, u8 h) { bmp(x, y, font_gfx, wb, h, PEN_BG); }

static void plot(u16 x, u8 y, u8 pen) {
  u8 *a = SCR + row_off[y] + (x >> 2);
  u8 k = x & 3, m = 0x88 >> k;
  *a = (*a & ~m) | (((pen & 1) ? 0x80 : 0) >> k) | (((pen & 2) ? 0x08 : 0) >> k);
}
static void hline(u16 x, u8 y, u8 n, u8 pen) {   /* whole bytes in the middle, pixels at the ends */
  u8 *d, v = ((pen & 1) ? 0xF0 : 0) | ((pen & 2) ? 0x0F : 0);
  while ((u8)x & 3) { plot(x, y, pen); x++; n--; }
  d = SCR + row_off[y] + (x >> 2);
  for (; n >= 4; n -= 4, x += 4) *d++ = v;
  while (n) { plot(x, y, pen); x++; n--; }
}
static void ring(u16 x, u8 y, u8 w, u8 h, u8 pen) {   /* rounded rectangle, 1 px */
  u8 i;
  hline(x + 2, y, w - 4, pen); hline(x + 2, y + h - 1, w - 4, pen);
  for (i = 2; i < h - 2; i++) { plot(x, y + i, pen); plot(x + w - 1, y + i, pen); }
  plot(x + 1, y + 1, pen); plot(x + w - 2, y + 1, pen); plot(x + 1, y + h - 2, pen); plot(x + w - 2, y + h - 2, pen);
}
static void text(u8 x, u8 y, const char *s, u8 pen) {
  while (*s) { bmp(x, y, font_gfx + (((u8)*s - 32) << 3), 1, 8, pen); x += 4; s++; }
}
static void num(u8 x, u8 y, u8 n, u8 pen) {
  char b[3];
  if (n >= 10) { b[0] = '0' + n / 10; b[1] = '0' + n % 10; b[2] = 0; }
  else { b[0] = '0' + n; b[1] = 0; }
  text(x, y, b, pen);
}
/* ---------------------------------------------------------------- cards
 * A card is put together in cb, one bit per pixel (1 = paper, 0 = ink), and goes to the screen in one blit.
 * Every place keeps its last face, so the second buffer, the cursor and a blink only blit it again. */
#define CB 5                                           /* bytes per row: 40 pixels */
#define CBN (CARD_H * CB + 1)
static u8 spare[CBN], faces[NSLOT + NHAND][CBN];
static VSlot made[NSLOT + NHAND];                      /* what each kept face shows */
static u8 *cb;
static void ink(u8 x, u8 y, u8 bits) {                 /* eight pixels at any x */
  u8 *p = cb + (u16)y * CB + (x >> 3), k = x & 7;
  *p &= ~(u8)(bits >> k);
  if (k) p[1] &= ~(u8)(bits << (8 - k));
}
static void c_digit(u8 x, u8 y, u8 d) {
  const u8 *g = font_gfx + ((u16)(d + 16) << 3);
  u8 r;
  for (r = 0; r < 7; r++) ink(x, y + r, *g++);
}
static void c_tiny(u8 y, const char *s) {              /* a name, centred */
  u8 x = 20 - ((u8)strlen(s) << 1), r;
  for (; *s; s++, x += 4) {
    const u8 *g;
    if (*s == ' ') continue;
    g = tiny_gfx + (u8)((*s >= 'A' ? *s - 'A' : *s - '0' + 26) * 5);
    for (r = 0; r < 5; r++) ink(x, y + r, *g++);
  }
}
static void c_shape(u8 h) {                            /* solid, rounded corners */
  u8 *e = cb + (u16)(h - 1) * CB;
  memset(cb, 0xFF, (u16)h * CB);
  cb[0] = e[0] = 0x3F; cb[4] = e[4] = 0xFC;
  cb[CB] = e[-CB] = 0x7F; cb[CB + 4] = e[4 - CB] = 0xFE;
}
static void c_off(u8 h) {                              /* paper and ink change places inside the edge */
  u8 *p = cb + CB, r;
  for (r = h - 2; r; r--) {
    *p++ ^= 0x7F; *p++ ^= 0xFF; *p++ ^= 0xFF; *p++ ^= 0xFF; *p++ ^= 0xFE;
  }
  cb[CB] = cb[(u16)(h - 2) * CB] = 0x40; cb[CB + 4] = cb[(u16)(h - 2) * CB + 4] = 0x02;
}
static void c_face(u8 h, u8 grp, u8 str, u8 hp, u8 mx, const char *name) {
  u8 k, r, x;
  const u8 *g = icon_gfx + grp * 24;
  c_shape(h);
  if (str) {
    u8 x0 = 13, n = 6, c, y = 3, step = 4;
    x = 3;
    if (str > 9) { c_digit(3, 3, str / 10); x = 11; x0 = 21; n = 4; y = 2; step = 3; }
    c_digit(x, 3, str % 10);
    for (k = 0, c = 0, x = x0; k < mx && k < 12; k++) {     /* life: a square each, a dot where one is lost */
      if (k < hp) { ink(x, y, 0xE0); ink(x, y + 1, 0xE0); if (step == 4) ink(x, y + 2, 0xE0); }
      else ink(x, y + 1, 0x40);
      x += 4;
      if (++c == n) { c = 0; x = x0; y += step; }
    }
  } else c_tiny(4, "GOD");
  c_tiny(13, name);
  for (r = 0; r < 12; r++) { ink(14, 23 + r, *g++); ink(22, 23 + r, *g++); }
}

/* ---------------------------------------------------------------- layout: your army on the left, his on the right */
static const u8 SLOT_X[4] = {X(276), X(232), X(48), X(4)};      /* opponent back, opponent front, your front, your back */
#define LANE 45
#define HAND_X(k) (X(52) + (k) * X(44))
#define HAND_Y 139
#define HAND_UP 4
#define MID_Y 59
#define FIELD_H (2 * LANE + CARD_H)
#define LINE_Y 182

/* the kept face of place i; 1 if it must be drawn anew */
static u8 stale(u8 i, const VSlot *want) {
  cb = faces[i];
  if (!memcmp(&made[i], want, sizeof(VSlot))) return 0;
  made[i] = *want;
  return 1;
}

static void draw_slot(u8 i, const VSlot *s) {
  u8 x = SLOT_X[i / 3], y = (i % 3) * LANE, pen = i < 6 ? PEN_FOE : PEN_YOU;
  if (s->grp == NONE) {                /* an empty place: an outline under the cursor, when choosing where to stand */
    clear(x, y, CB, CARD_H);
    if (s->flags & VF_MARK) ring((u16)x << 1, y, CARD_W, CARD_H, PEN_TXT);
    return;
  }
  if (s->flags & (VF_HURT | VF_MARK)) pen = PEN_TXT;
  {
    static VSlot w;
    w = *s; w.flags &= VF_STUN; w.pad = 1;
    if (stale(i, &w)) {
      c_face(CARD_H, s->grp, s->str, s->hp, s->mx, s->name);
      if (w.flags) c_off(CARD_H);
    }
  }
  bmp(x, y, cb, CB, CARD_H, pen);
  if (s->flags & VF_SHIELD) ring((u16)x << 1, y, CARD_W, CARD_H, PEN_TXT);
}

static void draw_hand(u8 k, const VCard *c, u8 raised) {
  u8 x = HAND_X(k), y = raised ? HAND_Y - HAND_UP : HAND_Y;
  if (c->grp == NONE) { clear(x, HAND_Y - HAND_UP, CB, HAND_H + HAND_UP); return; }
  clear(x, raised ? HAND_Y + HAND_H - HAND_UP : HAND_Y - HAND_UP, CB, HAND_UP);      /* the strip it leaves free */
  if (c->flags & VF_BACK) {            /* face down; on the deck, how many cards are left */
    u8 r, i;
    cb = spare;
    c_shape(HAND_H); c_off(HAND_H);
    for (r = 3; r < HAND_H - 3; r++) {
      u8 *p = cb + (u16)r * CB, edge = r == 3 || r == HAND_H - 4, dots = r > 5 && r < HAND_H - 6 && !(r & 1);
      p[0] |= edge ? 0x1F : 0x10; p[4] |= edge ? 0xF8 : 0x08;
      if (edge) p[1] = p[2] = p[3] = 0xFF;
      else if (dots && !(c->str && r > 12 && r < 27)) for (i = 1; i < 4; i++) p[i] = (r & 2) ? 0x88 : 0x22;
    }
    bmp(x, y, cb, CB, HAND_H, raised ? PEN_TXT : PEN_YOU);
    if (c->str) num(x + (c->str > 9 ? 6 : 8), y + 16, c->str, PEN_TXT);
    return;
  }
  {
    static VSlot w;
    w.grp = c->grp; w.str = c->str; w.hp = w.mx = c->hp; w.flags = 0; w.pad = 1;
    memcpy(w.name, c->name, 10);
    if (stale(NSLOT + k, &w)) c_face(HAND_H, c->grp, c->str, c->hp, c->hp, c->name);
  }
  bmp(x, y, cb, CB, HAND_H, raised ? PEN_TXT : PEN_YOU);
}

/* The rival's hand and pile share a 48 x 32 bitmap in the lower right.
 * The 12 x 12 symbols start at x=276,290,304. Only the hand compacts. */
#define FOE_STRIDE 6
#define FOE_ROW 17
_Static_assert(FOE_STRIDE * 32 <= sizeof spare, "foe hand bitmap");

static void foe_pile(void) {
  /* 5 x 7 digits leave space for the double edge in the last 16 pixels. */
  static const u8 digits[10][7] = {
    {14,17,17,17,17,17,14}, {4,12,4,4,4,4,14}, {14,17,1,2,4,8,31},
    {30,1,1,14,1,1,30}, {2,6,10,18,31,2,2}, {31,16,16,30,1,1,30},
    {14,16,16,30,17,17,14}, {31,1,2,4,8,8,8}, {14,17,17,14,17,17,14},
    {14,17,17,15,1,1,14}
  };
  u8 *p = spare + (FOE_ROW - 1) * FOE_STRIDE + 3;
  u8 r, tens = view.edeck / 10;
  const u8 *a = digits[tens], *b = digits[view.edeck % 10];
  for (r = 0; r < 15; r++, p += FOE_STRIDE) {
    u16 bits = 0;
    if (r == 0 || r == 12) bits = 0xFFF0;
    if (r > 0 && r < 12) { p[0] |= 1; bits = 0x0008; }
    if (r >= 2 && r <= 13) bits |= 2;
    if (r == 14) bits = 0x7FFC;
    if (r >= 3 && r < 10) {
      if (tens) bits |= ((u16)*a++ << 10) | ((u16)*b++ << 4);
      else bits |= (u16)*b++ << 7;
    }
    p[1] = bits >> 8; p[2] = (u8)bits;
  }
}
static void draw_foe_hand(void) {
  static const u8 shift[3] = {4, 2, 0};
  u8 k, n = 0;
  memset(spare, 0, FOE_STRIDE * 32);
  for (k = 0; k < NHAND; k++) {
    const u8 *g;
    u8 *p, r, col;
    if (view.ehand[k] == NONE) continue;
    g = icon_gfx + view.ehand[k] * 24;
    col = n < 3 ? n : n - 3;
    p = spare + (n < 3 ? 0 : FOE_ROW * FOE_STRIDE) + col * 2;
    for (r = 0; r < 12; r++, g += 2, p += FOE_STRIDE) {
      u16 bits = (((u16)g[0] << 8) | g[1]) >> shift[col];
      p[0] = bits >> 8; p[1] = (u8)bits;
    }
    n++;
  }
  if (view.edeck) foe_pile();
  bmp(X(272), 144, spare, FOE_STRIDE, 32, PEN_FOE);
}

static void draw_round(u8 was) {
  if (!was) clear(X(100), 117, 15, 8);
  clear(X(100), 2, 15, 8);
  if (!view.round) text(X(100), 117, "KEEP THIS HAND?", PEN_TXT);
  else if (view.round != 0xFF) {
    text(view.round > 9 ? X(128) : X(132), 2, "ROUND", PEN_TXT);
    num(view.round > 9 ? X(176) : X(180), 2, view.round, PEN_TXT);
  }
}

static void draw_die(u8 x, u8 v, u8 kind, u8 pen) {   /* x: centre in px/2 */
  if (kind == 6) bmp(x - 4, MID_Y + 3, dice_gfx + (v - 1) * 32, 2, 16, pen);
  else {
    bmp(x - 6, MID_Y + 3, frame_d20, 3, 16, pen);
    if (v >= 10) num(x - 4, MID_Y + 7, v, PEN_TXT); else num(x - 2, MID_Y + 7, v, PEN_TXT);
  }
}
static void big_text(u8 x, u8 y, const char *s, u8 pen);
static void draw_middle(void) {
  static const char *const BIG[4] = {"", "VICTORY", "DEFEAT", "A DRAW"};
  clear(X(100), MID_Y + 3, 15, 16);
  if (view.big) big_text(view.big == 1 ? X(104) : X(112), MID_Y + 3, BIG[view.big], view.big == 2 ? PEN_FOE : PEN_YOU);
  if (view.dk[0]) draw_die(X(144), view.die[0], view.dk[0], PEN_YOU);
  if (view.dk[1]) draw_die(X(176), view.die[1], view.dk[1], PEN_FOE);
}

static void draw_line(u8 r) {
  const char *s = view.line[r];
  u8 n = (u8)strlen(s);
  clear(0, LINE_Y + r * 9, 40, 8);
  text(X(160) - n * 2, LINE_Y + r * 9, s, view.lcol[r]);
}

/* ---------------------------------------------------------------- frame */
void render(void) {
  View *o = &shown[back];
  u8 k;
  if (o->round != view.round) { draw_round(o->round); o->round = view.round; }
  if (o->edeck != view.edeck || memcmp(o->ehand, view.ehand, NHAND)) {
    draw_foe_hand(); o->edeck = view.edeck; memcpy(o->ehand, view.ehand, NHAND);
  }
  for (k = 0; k < NSLOT; k++)
    if (memcmp(&o->slot[k], &view.slot[k], sizeof(VSlot))) { draw_slot(k, &view.slot[k]); o->slot[k] = view.slot[k]; }
  if (o->dk[0] != view.dk[0] || o->dk[1] != view.dk[1] || o->big != view.big) {
    draw_middle(); o->big = view.big; o->die[0] = view.die[0]; o->die[1] = view.die[1]; o->dk[0] = view.dk[0]; o->dk[1] = view.dk[1];
  } else if (o->die[0] != view.die[0] || o->die[1] != view.die[1]) {      /* a spinning die: only its face */
    if (view.dk[0] && o->die[0] != view.die[0]) draw_die(X(144), view.die[0], view.dk[0], PEN_YOU);
    if (view.dk[1] && o->die[1] != view.die[1]) draw_die(X(176), view.die[1], view.dk[1], PEN_FOE); o->die[0] = view.die[0]; o->die[1] = view.die[1]; o->dk[0] = view.dk[0]; o->dk[1] = view.dk[1];
  }
  for (k = 0; k < NHAND; k++) {
    u8 r = view.sel == k;
    if (memcmp(&o->hand[k], &view.hand[k], sizeof(VCard)) || r != (o->sel == k)) draw_hand(k, &view.hand[k], r);
    o->hand[k] = view.hand[k];
  }
  o->sel = view.sel;
  for (k = 0; k < 2; k++)
    if (o->lcol[k] != view.lcol[k] || strcmp(o->line[k], view.line[k])) {
      draw_line(k); o->lcol[k] = view.lcol[k]; strcpy(o->line[k], view.line[k]);
    }
}

static void make_lut(void) {
  u8 p, side;
  u8 *t = LUT;
  for (p = 1; p < 4; p++) for (side = 0; side < 2; side++) {    /* a page for the left half, a page for the right */
    u16 v;
    for (v = 0; v < 256; v++) {
      u8 n = side ? (u8)v & 15 : (u8)v >> 4;
      *t++ = ((p & 1) ? n << 4 : 0) | ((p & 2) ? n : 0);
    }
  }
}

/* everything differs from what the buffers show: draw it all in both */
void render_reset(void) {
  memset(shown, 0xAA, sizeof shown);
  memset(made, 0, sizeof made);
  shown[0].line[0][0] = shown[0].line[1][0] = shown[1].line[0][0] = shown[1].line[1][0] = 1;
  shown[0].line[0][1] = shown[0].line[1][1] = shown[1].line[0][1] = shown[1].line[1][1] = 0;
}

/* ---------------------------------------------------------------- title */
static u8 bigbuf[32];
static void big_text(u8 x, u8 y, const char *s, u8 pen) {   /* letters at twice the size */
  while (*s) {
    const u8 *g = font_gfx + (((u8)*s - 32) << 3);
    u8 r, i;
    for (r = 0; r < 8; r++) {
      u16 w = 0;
      for (i = 0; i < 8; i++) if (g[r] & (0x80 >> i)) w |= 0xC000 >> (i * 2);
      bigbuf[r * 4] = bigbuf[r * 4 + 2] = (u8)(w >> 8);
      bigbuf[r * 4 + 1] = bigbuf[r * 4 + 3] = (u8)w;
    }
    bmp(x, y, bigbuf, 2, 16, pen);
    x += 8; s++;
  }
}
void title_menu(void) {              /* the chosen word: white, in a frame */
  ring(98, 166, 50, 19, watch ? PEN_BG : PEN_TXT); ring(162, 166, 58, 19, watch ? PEN_TXT : PEN_BG);
  text(X(108), 172, "PLAY", watch ? PEN_FOE : PEN_TXT); text(X(172), 172, "WATCH", watch ? PEN_TXT : PEN_FOE);
}
void title_draw(void) {
  u8 x;
  make_lut();
  memset(SCR, 0, 0x4000);
  for (x = X(16); x < X(304); x += 4) { bmp(x, 52, meander_gfx, 1, 6, PEN_FOE); bmp(x, 104, meander_gfx, 1, 6, PEN_FOE); }
  big_text(X(88), 70, "STRATEGOS", PEN_YOU);
  text(X(28), 124, "A DUEL OF HEROES, BEASTS AND GODS", PEN_TXT);
  title_menu();
}

static void blank_field(void) {        /* what never changes: a meander before each front line */
  u8 y, h;
  memset(SCR, 0, 0x4000);
  for (y = 0; y < FIELD_H; y += 8) {
    h = FIELD_H - y; if (h > 8) h = 8;
    bmp(X(92), y, upright_gfx, 1, h, PEN_FOE); bmp(X(220), y, upright_gfx + 8, 1, h, PEN_FOE);
  }
}
void clear_screens(void) {
  make_lut();
  set_cfg(3); blank_field();
  set_cfg(1); blank_field();
}
