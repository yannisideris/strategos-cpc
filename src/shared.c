/* STRATEGOS - shared bank (extra block 7 at &C000): view, keys, dice, sound, main loop */
#include "common.h"

View view;
u8 back, sound_on = 1, quit;
u8 watch, autoplay, waitkey;
u16 stats[4];
u16 rs = 0xACE1;
u8 kcur[10], khit[10];
static u8 last_vs;

/* palette A: Black, Orange (copper), Bright White (platinum), Lime; border black (hardware numbers) */
static const u8 PAL[5] = {0x14, 0x0E, 0x0B, 0x1A, 0x14};

/* keys held now or pressed at any time since the last read */
void read_keys(void) {
  u8 k;
  __asm__("di");
  for (k = 0; k < 10; k++) { kcur[k] = keylatch[k]; keylatch[k] = keymap[k]; khit[k] = keyedge[k]; keyedge[k] = 0; }
  __asm__("ei");
}

/* ---------------------------------------------------------------- dice
 * A 16-bit xorshift, stirred every frame with the 300 Hz interrupt counter and the Z80's R register,
 * and again with every key press: when the player stops a die, the exact moment decides it. */
static void step(void) { rs ^= rs << 7; rs ^= rs >> 9; rs ^= rs << 8; }
void stir(void) {
  rs ^= ((u16)get_r() << 8) | int_count;
  if (!rs) rs = 0xACE1;
  step();
}
u8 rnd(u8 n) {
  step();
  return (u8)(((u16)(u8)(rs >> 8) * n) >> 8);
}

/* ---------------------------------------------------------------- sound: 3 channels of simple effects, 50 Hz */
typedef struct { u16 p0; i8 dp; u8 v0, decay, len, noise, next; } Sfx;
static const Sfx SFX[] = {
  {0, 0, 0, 0, 0, 0, 0},
  {60, 0, 9, 3, 2, 0, 0},           /* cursor tick */
  {300, -20, 13, 2, 6, 0, 0},       /* card placed */
  {30, 0, 15, 3, 4, 1, 0},          /* clang */
  {900, 0, 14, 2, 6, 0, 0},         /* not possible */
  {200, 25, 15, 1, 9, 0, 0},        /* falls */
  {119, 0, 13, 1, 7, 0, 7}, {95, 0, 13, 1, 7, 0, 8}, {80, 0, 13, 1, 7, 0, 9}, {60, 0, 14, 1, 14, 0, 0},       /* victory */
  {142, 0, 13, 1, 9, 0, 11}, {179, 0, 13, 1, 9, 0, 12}, {213, 0, 13, 1, 9, 0, 13}, {284, 0, 14, 1, 14, 0, 0}, /* defeat */
};
volatile u8 sfx_req[3];
static u8 ch_id[3], ch_t[3], ch_v[3], next_ch;
static u16 ch_p[3];
void sound_tick(void) {
  u8 c, mix = 0x3F;
  for (c = 0; c < 3; c++) {
    u8 r = sfx_req[c];
    if (r) { sfx_req[c] = 0; ch_id[c] = r; ch_t[c] = 0; ch_p[c] = SFX[r].p0; ch_v[c] = SFX[r].v0; }
    if (ch_id[c]) {
      const Sfx *s = &SFX[ch_id[c]];
      if (ch_t[c] >= s->len) {
        if (s->next) { ch_id[c] = s->next; s = &SFX[s->next]; ch_t[c] = 0; ch_p[c] = s->p0; ch_v[c] = s->v0; }
        else { ch_id[c] = 0; psg_shadow[8 + c] = 0; continue; }
      }
      psg_shadow[c * 2] = (u8)ch_p[c];
      psg_shadow[c * 2 + 1] = (u8)(ch_p[c] >> 8) & 15;
      psg_shadow[8 + c] = sound_on ? ch_v[c] : 0;
      if (s->noise) { mix &= ~(8 << c); psg_shadow[6] = (u8)(ch_p[c] >> 6) & 31; }
      else mix &= ~(1 << c);
      ch_p[c] += s->dp;
      if (ch_v[c] > s->decay) ch_v[c] -= s->decay; else ch_v[c] = 0;
      ch_t[c]++;
    }
  }
  psg_shadow[7] = mix;
}
void sfx(u8 id) {
  u8 c;
  for (c = 0; c < 3; c++) if (!ch_id[c] && !sfx_req[c]) { sfx_req[c] = id; return; }
  sfx_req[next_ch] = id;
  if (++next_ch == 3) next_ch = 0;
}

/* ---------------------------------------------------------------- frame flip */
static void flip(void) {
  u8 v;
  crtc_base(back ? 0x10 : 0x30);   /* show the buffer just drawn */
  v = vsync_count;
  while (vsync_count == v) ;       /* the other buffer is off screen from here */
  back ^= 1;
}
static void wait_vs(void) { while (vsync_count == last_vs) ; last_vs = vsync_count; }

void main(void) {
  hw_init();
  set_inks(PAL);
  for (;;) {
    if (!autoplay) {                 /* title: waiting here also stirs the dice */
      set_cfg(1);
      title_draw();
      crtc_base(0x10);
      read_keys();
      for (;;) {
        wait_vs();
        read_keys();
        stir();
        {
          u8 w = watch;
          if (kedge(1, 1) || kedge(9, 4) || kedge(4, 4)) w = 0;      /* left: PLAY, right: WATCH */
          if (kedge(0, 2) || kedge(9, 8) || kedge(3, 8)) w = 1;
          if (w != watch) { watch = w; title_menu(); sfx(SF_MOVE); }
        }
        if (kedge(5, 128) || kedge(9, 32) || kedge(9, 16) || kedge(2, 4)) break;
      }
    }
    set_cfg(1);
    clear_screens();
    render_reset();
    set_cfg(2);
    logic_new_game();
    back = 0;
    quit = 0;
    last_vs = vsync_count;
    while (!quit) {
      wait_vs();
      read_keys();
      stir();
      set_cfg(2);
      logic_frame();
      set_cfg(back ? 1 : 3);
      render();
      flip();
    }
  }
}
