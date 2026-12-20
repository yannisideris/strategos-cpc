/* STRATEGOS - Amstrad CPC 6128 : shared declarations
 *
 * Memory (Gate Array RAM configurations, as in Kastro CPC):
 *   SHARED  extra block 7 at &C000  - visible in C1, C2 and C3: main loop, interrupt, sound, keys, dice, view
 *   RENDER  base block 0 at &0000   - C1/C3: drawing code and graphics; the back buffer is always at &4000
 *   LOGIC   extra blocks 4-6, &0000-&BFFF - C2: rules, opponent, card data, narration
 * Code in one bank may only call its own bank and SHARED. The logic fills the View; the renderer
 * draws only the parts of it that differ from what each screen buffer shows.
 */
#ifndef COMMON_H
#define COMMON_H
#include <string.h>

typedef unsigned char u8;
typedef signed char i8;
typedef unsigned int u16;
typedef signed int i16;

#define NONE 0xFF

/* one unit on the field, as the renderer sees it (16 bytes) */
typedef struct {
  u8 grp;               /* icon (card group), NONE = empty place */
  u8 str, hp, mx;       /* strength, hit points now and at full */
  u8 flags;             /* VF_ bits */
  char name[10];        /* short name */
  u8 pad;
} VSlot;
/* one card in a hand (14 bytes) */
typedef struct { u8 grp, str, hp, flags; char name[10]; } VCard;
#define VF_HERO 1
#define VF_MARK 2       /* a white card: the cursor, acting or targeted */
#define VF_WEAK 4
#define VF_SHIELD 8   /* a white edge */
#define VF_BACK 32    /* a hand card still face down */
#define VF_STUN 16    /* turned off: black, only its outline and ink in colour */

#define VF_HURT 64    /* struck just now: the whole card blinks white */

#define NSLOT 12        /* columns, top to bottom: 0-2 opponent back, 3-5 opponent front, 6-8 your front, 9-11 your back */
#define NHAND 5
typedef struct {
  VSlot slot[NSLOT];
  VCard hand[NHAND];
  u8 sel;               /* raised hand card, NONE = none */
  u8 ehand[NHAND];      /* opponent's hand: groups, NONE = empty */
  u8 round;
  u8 die[2];            /* yours, theirs: value 1..20 */
  u8 dk[2];             /* kind: 0 hidden, 6 = D6, 20 = D20 */
  char line[2][41];     /* narration, centred */
  u8 lcol[2];           /* pens */
  u8 big;               /* the end of a battle, large in the middle: 0 none, 1 victory, 2 defeat, 3 draw */
  u8 edeck;             /* cards left in the opponent's deck */
} View;

/* pens */
#define PEN_BG 0
#define PEN_FOE 1       /* copper */
#define PEN_TXT 2       /* platinum */
#define PEN_YOU 3       /* lime */

/* ---- hardware layer (hw.asm) ---- */
extern volatile u8 vsync_count, int_count;
extern volatile u8 keymap[10], keylatch[10], keyedge[10];
extern u8 psg_shadow[14];
extern u16 bl_addr;
extern const u8 *bl_src;
extern u8 bl_w, bl_h, bl_pen;
extern void hw_init(void);
extern void crtc_base(u8 r12) __z88dk_fastcall;
extern void set_inks(const u8 *t) __z88dk_fastcall;
extern void set_cfg(u8 c) __z88dk_fastcall;
extern u8 get_r(void);
extern void blit(void);

/* ---- shared (shared.c) ---- */
extern View view;
extern u8 back, sound_on, quit;
extern u8 watch;                  /* chosen on the title: the computer plays your side too, at the usual pace */
extern u8 autoplay, waitkey;      /* test harness: both sides played by the computer; logic waits for a key */
extern u16 stats[4];              /* test harness: your wins, their wins, draws, rounds played */
extern u16 rs;
extern u8 kcur[10], khit[10];
extern void read_keys(void);
extern void sfx(u8 id);
extern u8 rnd(u8 n);              /* 0..n-1 */
extern void stir(void);           /* mix the time and the R register into the dice */

/* ---- logic entry points (logic.c, call with set_cfg(2)) ---- */
extern void logic_new_game(void);
extern void logic_frame(void);
/* ---- render entry points (render.c, call with set_cfg(1) or (3)) ---- */
extern void render(void);
extern void render_reset(void);
extern void clear_screens(void);
extern void title_draw(void);
extern void title_menu(void);

enum { SF_NONE, SF_MOVE, SF_PLACE, SF_HIT, SF_NOPE, SF_DIE, SF_WIN, SF_LOSE = SF_WIN + 4 };

#define key(line, bit) (!(kcur[line] & (bit)))
#define kedge(line, bit) (khit[line] & (bit))
_Static_assert(sizeof(VSlot) == 16, "VSlot size");
#endif
