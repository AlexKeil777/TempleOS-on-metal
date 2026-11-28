// phoneui.c - what makes TempleOS usable on a phone, done the way TempleOS
// would see hardware: the on-screen keyboard produces the same PS/2 scan codes
// a keyboard would, the touchscreen produces mouse moves and clicks, and the
// power key locks and unlocks the screen.  TempleOS itself is unchanged.
//
// Runs in the timer interrupt (100 Hz), so the keyboard still works when a
// HolyC program hangs: Ctrl+Alt+C breaks it, as on a PC.
//
// Layout, landscape (top of the phone to the left):
//   X 0..519      left half of the keyboard
//   X 520..2439   TempleOS, 640x480 at 3x
//   X 2440..2959  right half of the keyboard
#include <string.h>

#include "font8x8.h"
#include "kernel.h"

// ---- TempleOS scan codes (KernelA.HH SCf_*) ----
#define SCF_KEY_UP (1 << 8)
#define SCF_SHIFT (1 << 9)
#define SCF_CTRL (1 << 10)
#define SCF_ALT (1 << 11)
#define SCF_CAPS (1 << 12)
#define SCF_NO_SHIFT (1 << 30)
#define SC_SHIFT 0x2A
#define SC_CTRL 0x1D
#define SC_ALT 0x38

// ---- colors: TempleOS's palette indices ----
enum { BLACK, BLUE, GREEN, CYAN, RED, PURPLE, BROWN, LTGRAY, DKGRAY, LTBLUE, LTGREEN, LTCYAN, LTRED, LTPURPLE, YELLOW, WHITE };
#define C(i) palette_rgb(i)

// ---- the keys ----
enum { K_KEY, K_SHIFT, K_CTRL, K_ALT, K_FN, K_RCLICK, K_PAD };
struct key {
  int side, col, row, w;  // side 0 left, 1 right; 5 columns x 8 rows per side
  const char *label, *shifted;
  int sc, fn_sc, kind;
};
#define ROWS 8
#define COLS 5
#define KW (STRIP_W / COLS)  // 104 px
#define KH (LS_H / ROWS)     // 180 px

static const struct key keys[] = {
    // left half
    {0, 0, 0, 1, "Esc", 0, 0x01, 0, K_KEY}, {0, 1, 0, 1, "`", "~", 0x29, 0, K_KEY},
    {0, 2, 0, 1, "-", "_", 0x0C, 0x57, K_KEY}, {0, 3, 0, 1, "=", "+", 0x0D, 0x58, K_KEY},
    {0, 4, 0, 1, "Tab", 0, 0x0F, 0, K_KEY},
    {0, 0, 1, 1, "1", "!", 0x02, 0x3B, K_KEY}, {0, 1, 1, 1, "2", "@", 0x03, 0x3C, K_KEY},
    {0, 2, 1, 1, "3", "#", 0x04, 0x3D, K_KEY}, {0, 3, 1, 1, "4", "$", 0x05, 0x3E, K_KEY},
    {0, 4, 1, 1, "5", "%", 0x06, 0x3F, K_KEY},
    {0, 0, 2, 1, "q", "Q", 0x10, 0, K_KEY}, {0, 1, 2, 1, "w", "W", 0x11, 0, K_KEY},
    {0, 2, 2, 1, "e", "E", 0x12, 0, K_KEY}, {0, 3, 2, 1, "r", "R", 0x13, 0, K_KEY},
    {0, 4, 2, 1, "t", "T", 0x14, 0, K_KEY},
    {0, 0, 3, 1, "a", "A", 0x1E, 0, K_KEY}, {0, 1, 3, 1, "s", "S", 0x1F, 0, K_KEY},
    {0, 2, 3, 1, "d", "D", 0x20, 0, K_KEY}, {0, 3, 3, 1, "f", "F", 0x21, 0, K_KEY},
    {0, 4, 3, 1, "g", "G", 0x22, 0, K_KEY},
    {0, 0, 4, 1, "z", "Z", 0x2C, 0, K_KEY}, {0, 1, 4, 1, "x", "X", 0x2D, 0, K_KEY},
    {0, 2, 4, 1, "c", "C", 0x2E, 0, K_KEY}, {0, 3, 4, 1, "v", "V", 0x2F, 0, K_KEY},
    {0, 4, 4, 1, "b", "B", 0x30, 0, K_KEY},
    {0, 0, 5, 2, "Shift", 0, SC_SHIFT, 0, K_SHIFT}, {0, 2, 5, 1, "Ctrl", 0, SC_CTRL, 0, K_CTRL},
    {0, 3, 5, 1, "Alt", 0, SC_ALT, 0, K_ALT}, {0, 4, 5, 1, "Fn", 0, 0, 0, K_FN},
    {0, 0, 6, 2, "R-Clk", 0, 0, 0, K_RCLICK}, {0, 2, 6, 3, "Space", 0, 0x39, 0, K_KEY},
    {0, 0, 7, 1, "\x1b", 0, 0x4B, 0x47, K_KEY}, {0, 1, 7, 1, "\x19", 0, 0x50, 0x51, K_KEY},
    {0, 2, 7, 1, "\x18", 0, 0x48, 0x49, K_KEY}, {0, 3, 7, 1, "\x1a", 0, 0x4D, 0x4F, K_KEY},
    {0, 4, 7, 1, "Pad", 0, 0, 0, K_PAD},
    // right half
    {1, 0, 0, 1, "[", "{", 0x1A, 0, K_KEY}, {1, 1, 0, 1, "]", "}", 0x1B, 0, K_KEY},
    {1, 2, 0, 1, "\\", "|", 0x2B, 0, K_KEY}, {1, 3, 0, 1, "'", "\"", 0x28, 0, K_KEY},
    {1, 4, 0, 1, "Bksp", 0, 0x0E, 0x52, K_KEY},
    {1, 0, 1, 1, "6", "^", 0x07, 0x40, K_KEY}, {1, 1, 1, 1, "7", "&", 0x08, 0x41, K_KEY},
    {1, 2, 1, 1, "8", "*", 0x09, 0x42, K_KEY}, {1, 3, 1, 1, "9", "(", 0x0A, 0x43, K_KEY},
    {1, 4, 1, 1, "0", ")", 0x0B, 0x44, K_KEY},
    {1, 0, 2, 1, "y", "Y", 0x15, 0, K_KEY}, {1, 1, 2, 1, "u", "U", 0x16, 0, K_KEY},
    {1, 2, 2, 1, "i", "I", 0x17, 0, K_KEY}, {1, 3, 2, 1, "o", "O", 0x18, 0, K_KEY},
    {1, 4, 2, 1, "p", "P", 0x19, 0, K_KEY},
    {1, 0, 3, 1, "h", "H", 0x23, 0, K_KEY}, {1, 1, 3, 1, "j", "J", 0x24, 0, K_KEY},
    {1, 2, 3, 1, "k", "K", 0x25, 0, K_KEY}, {1, 3, 3, 1, "l", "L", 0x26, 0, K_KEY},
    {1, 4, 3, 1, ";", ":", 0x27, 0, K_KEY},
    {1, 0, 4, 1, "n", "N", 0x31, 0, K_KEY}, {1, 1, 4, 1, "m", "M", 0x32, 0, K_KEY},
    {1, 2, 4, 1, ",", "<", 0x33, 0, K_KEY}, {1, 3, 4, 1, ".", ">", 0x34, 0, K_KEY},
    {1, 4, 4, 1, "/", "?", 0x35, 0, K_KEY},
    {1, 0, 5, 1, "Fn", 0, 0, 0, K_FN}, {1, 1, 5, 1, "Alt", 0, SC_ALT, 0, K_ALT},
    {1, 2, 5, 1, "Ctrl", 0, SC_CTRL, 0, K_CTRL}, {1, 3, 5, 2, "Shift", 0, SC_SHIFT, 0, K_SHIFT},
    {1, 0, 6, 3, "Space", 0, 0x39, 0, K_KEY}, {1, 3, 6, 2, "Enter", 0, 0x1C, 0, K_KEY},
    {1, 0, 7, 1, "Home", 0, 0x47, 0, K_KEY}, {1, 1, 7, 1, "PgUp", 0, 0x49, 0, K_KEY},
    {1, 2, 7, 1, "PgDn", 0, 0x51, 0, K_KEY}, {1, 3, 7, 1, "End", 0, 0x4F, 0, K_KEY},
    {1, 4, 7, 1, "Del", 0, 0x53, 0, K_KEY},
};
#define NKEYS (int)(sizeof keys / sizeof keys[0])

// The TempleOS font has no arrows in 0x18..0x1B; these are drawn in its style.
static const uint64_t arrows[4] = {  // byte r is row r, bit c is column c (TempleOS's font layout)
    0x00181818187E3C18ul,  // up    (0x18)
    0x00183C7E18181818ul,  // down  (0x19)
    0x0010307F7F301000ul,  // right (0x1A)
    0x00080CFEFE0C0800ul,  // left  (0x1B)
};

// ---- state ----
static int shift, ctrl, alt, fn;  // 0 off, 1 one shot, 2 locked
static uint64_t last_mod_tap[4];
static int rclick_armed, touchpad;
static int locked, power_menu;
static int pressed[NKEYS];
static int repeat_key = -1;
static uint64_t repeat_at;
static unsigned last_buttons;
static uint64_t power_down_at, last_input;
static int ms_x = 320, ms_y = 240, ms_z, ms_btn;
static int pc_shift, pc_ctrl, pc_alt;  // a real keyboard (QEMU)

#define AUTO_LOCK_SECONDS 120

struct finger {
  int active, zone, key;  // zone: 1 key, 2 picture, 3 lock swipe, 4 menu
  int x0, y0, x, y;
  uint64_t t0;
  int moved, fx, fy;  // touchpad: fractional motion
};
static struct finger fingers[10];
static uint64_t last_tap_end;
static int dragging;

// ---- event queue (interrupt -> process) ----
#define QN 256
static struct ui_event q[QN];
static volatile unsigned qhead, qtail;
volatile uint64_t ui_last_delivery;
volatile int ui_events_pending;
static volatile int rescue;

static void push(int kind, int64_t a, int64_t b, int64_t c, int64_t d) {
  uint64_t fl = irq_save();
  if (kind == 2 && qhead != qtail) {  // coalesce mouse moves with the same buttons
    struct ui_event *l = &q[(qhead - 1) % QN];
    if (l->kind == 2 && l->d == d && l->c == c) {
      l->a = a, l->b = b;
      irq_restore(fl);
      return;
    }
  }
  if (qhead - qtail < QN) {
    q[qhead % QN] = (struct ui_event){kind, a, b, c, d};
    qhead++;
  }
  ui_events_pending = 1;
  irq_restore(fl);
}

int ui_next_event(struct ui_event *e) {
  uint64_t fl = irq_save();
  ui_last_delivery = jiffies;
  int r = 0;
  if (qtail != qhead) {
    *e = q[qtail % QN];
    qtail++;
    r = 1;
  }
  ui_events_pending = qtail != qhead;
  irq_restore(fl);
  return r;
}

// ---- drawing ----
static int key_x(const struct key *k) { return (k->side ? LS_W - STRIP_W : 0) + k->col * KW; }

static void draw_glyph(int x, int y, int scale, uint32_t fg, unsigned char ch) {
  uint64_t g = ch >= 0x18 && ch <= 0x1B ? arrows[ch == 0x18 ? 0 : ch == 0x19 ? 1 : ch == 0x1A ? 2 : 3]
                                        : sys_font_std[ch];
  for (int r = 0; r < 8; r++)
    for (int c = 0; c < 8; c++)
      if ((g >> (r * 8 + c)) & 1) screen_fill(x + c * scale, y + r * scale, scale, scale, fg);
}

static void draw_label(int x, int y, int w, int h, const char *s, uint32_t fg) {
  int n = (int)strlen(s), scale = n <= 2 ? 6 : n <= 3 ? 4 : 3;
  while (scale > 2 && n * 8 * scale > w - 12) scale--;
  int tx = x + (w - n * 8 * scale) / 2, ty = y + (h - 8 * scale) / 2;
  for (int i = 0; i < n; i++) draw_glyph(tx + i * 8 * scale, ty, scale, fg, (unsigned char)s[i]);
}

static int mod_state(int kind) {
  return kind == K_SHIFT ? shift : kind == K_CTRL ? ctrl : kind == K_ALT ? alt : kind == K_FN ? fn
       : kind == K_RCLICK ? rclick_armed : kind == K_PAD ? touchpad * 2 : 0;
}

static void draw_key(int i) {
  if (locked || power_menu) return;
  const struct key *k = &keys[i];
  int x = key_x(k), y = k->row * KH, w = k->w * KW, h = KH;
  int st = mod_state(k->kind);
  uint32_t face = pressed[i] ? C(BLUE) : st == 2 ? C(CYAN) : st == 1 ? C(LTCYAN) : C(WHITE);
  uint32_t ink = pressed[i] || st == 2 ? C(WHITE) : C(BLUE);
  screen_fill(x, y, w, h, C(WHITE));
  screen_fill(x + 6, y + 6, w - 12, h - 12, C(BLUE));  // 1 TempleOS pixel (3 px) border
  screen_fill(x + 9, y + 9, w - 18, h - 18, face);
  const char *label = k->label;
  char fbuf[4];
  if (fn && k->fn_sc) {
    int fk = k->fn_sc - 0x3A;  // F1..F10 are 0x3B..0x44
    if (k->fn_sc >= 0x3B && k->fn_sc <= 0x44) {
      fbuf[0] = 'F', fbuf[1] = (char)('0' + fk % 10), fbuf[2] = 0;
      if (fk == 10) fbuf[1] = '1', fbuf[2] = '0', fbuf[3] = 0;
      label = fbuf;
    } else if (k->fn_sc == 0x57) label = "F11";
    else if (k->fn_sc == 0x58) label = "F12";
    else if (k->fn_sc == 0x47) label = "Home";
    else if (k->fn_sc == 0x4F) label = "End";
    else if (k->fn_sc == 0x49) label = "PgUp";
    else if (k->fn_sc == 0x51) label = "PgDn";
    else if (k->fn_sc == 0x52) label = "Ins";
  } else if (shift && k->shifted)
    label = k->shifted;
  draw_label(x + 9, y + 9, w - 18, h - 18, label, ink);
}

static void draw_keyboard(void) {
  if (!fb || screen_blank) return;
  screen_fill(0, 0, STRIP_W, LS_H, C(WHITE));
  screen_fill(LS_W - STRIP_W, 0, STRIP_W, LS_H, C(WHITE));
  for (int i = 0; i < NKEYS; i++) draw_key(i);
}

static void draw_text_center(int x0, int w, int y, int scale, uint32_t fg, const char *s) {
  int n = (int)strlen(s);
  for (int i = 0; i < n; i++) draw_glyph(x0 + (w - n * 8 * scale) / 2 + i * 8 * scale, y, scale, fg, (unsigned char)s[i]);
}

static void draw_lock_screen(void) {
  screen_fill(0, 0, STRIP_W, LS_H, C(BLUE));
  screen_fill(LS_W - STRIP_W, 0, STRIP_W, LS_H, C(BLUE));
  if (plat->rtc) {  // a clock only where there is one: the phone's needs a PMIC driver
    uint64_t t = boot_unix_time + now_ns() / 1000000000ul;
    char hm[6];
    int hh = (int)(t / 3600 % 24), mm = (int)(t / 60 % 60);
    hm[0] = (char)('0' + hh / 10), hm[1] = (char)('0' + hh % 10), hm[2] = ':', hm[3] = (char)('0' + mm / 10),
    hm[4] = (char)('0' + mm % 10), hm[5] = 0;
    draw_text_center(0, STRIP_W, 300, 10, C(WHITE), hm);
    draw_text_center(0, STRIP_W, 460, 3, C(LTCYAN), "UTC");
  } else {
    draw_text_center(0, STRIP_W, 380, 4, C(WHITE), "TempleOS");
  }
  draw_text_center(LS_W - STRIP_W, STRIP_W, 380, 4, C(YELLOW), "\x18");
  draw_text_center(LS_W - STRIP_W, STRIP_W, 560, 3, C(WHITE), "Swipe up");
  draw_text_center(LS_W - STRIP_W, STRIP_W, 620, 3, C(WHITE), "to unlock");
}

static const char *menu_items[4] = {"Power off", "Restart", "Download", "Cancel"};
static void draw_power_menu(void) {
  screen_fill(0, 0, STRIP_W, LS_H, C(WHITE));
  screen_fill(LS_W - STRIP_W, 0, STRIP_W, LS_H, C(WHITE));
  for (int i = 0; i < 4; i++) {
    int x = i < 2 ? 0 : LS_W - STRIP_W, y = (i % 2) * (LS_H / 2) + 60, h = LS_H / 2 - 120;
    screen_fill(x + 30, y, STRIP_W - 60, h, C(i == 3 ? BLUE : RED));
    screen_fill(x + 39, y + 9, STRIP_W - 78, h - 18, C(WHITE));
    draw_text_center(x, STRIP_W, y + h / 2 - 12, 3, C(i == 3 ? BLUE : RED), menu_items[i]);
  }
}

static void redraw_strips(void) {
  if (!fb || screen_blank) return;
  if (power_menu) draw_power_menu();
  else if (locked) draw_lock_screen();
  else draw_keyboard();
}

// ---- keys -> scan codes ----
static int64_t flags(void) {
  int64_t f = 0;
  f |= (shift || pc_shift) ? SCF_SHIFT : SCF_NO_SHIFT;
  if (ctrl || pc_ctrl) f |= SCF_CTRL;
  if (alt || pc_alt) f |= SCF_ALT;
  return f;
}
static void send_sc(int sc, int up) {
  int64_t s = (int64_t)sc | flags() | (up ? SCF_KEY_UP : 0);
  push(1, s, 0, 0, 0);
  int ch = sc == 0x2E ? 'c' : sc == 0x2D ? 'x' : 0;
  if (!up && ch && (ctrl || pc_ctrl) && (alt || pc_alt)) rescue = 1;  // Ctrl+Alt+C / X
}

static void release_one_shots(void) {
  int changed = 0;
  if (shift == 1) shift = 0, send_sc(SC_SHIFT, 1), changed = 1;
  if (ctrl == 1) ctrl = 0, send_sc(SC_CTRL, 1), changed = 1;
  if (alt == 1) alt = 0, send_sc(SC_ALT, 1), changed = 1;
  if (fn == 1) fn = 0, changed = 1;
  if (changed) redraw_strips();
}

static void key_down(int i) {
  const struct key *k = &keys[i];
  last_input = jiffies;
  pressed[i] = 1;
  if (k->kind == K_KEY) {
    int sc = fn && k->fn_sc ? k->fn_sc : k->sc;
    send_sc(sc, 0);
    repeat_key = i;
    repeat_at = jiffies + 500;
    draw_key(i);
    return;
  }
  int *m = k->kind == K_SHIFT ? &shift : k->kind == K_CTRL ? &ctrl : k->kind == K_ALT ? &alt
         : k->kind == K_FN ? &fn : NULL;
  if (m) {
    int slot = k->kind - K_SHIFT;
    int was = *m;
    if (was == 0) *m = 1;  // one shot
    else if (was == 1 && jiffies - last_mod_tap[slot] < 400) *m = 2;  // double tap: locked
    else *m = 0;
    last_mod_tap[slot] = jiffies;
    if (k->sc) {
      if (*m && !was) send_sc(k->sc, 0);
      if (!*m && was) send_sc(k->sc, 1);
    }
  } else if (k->kind == K_RCLICK) {
    rclick_armed = !rclick_armed;
  } else if (k->kind == K_PAD) {
    touchpad = !touchpad;
  }
  pressed[i] = 0;
  redraw_strips();
}

static void key_up(int i) {
  const struct key *k = &keys[i];
  if (!pressed[i]) return;
  pressed[i] = 0;
  if (repeat_key == i) repeat_key = -1;
  int sc = fn && k->fn_sc ? k->fn_sc : k->sc;
  send_sc(sc, 1);
  draw_key(i);
  release_one_shots();
}

static int key_at(int x, int y) {
  int side = x < STRIP_W ? 0 : x >= LS_W - STRIP_W ? 1 : -1;
  if (side < 0) return -1;
  int col = (x - (side ? LS_W - STRIP_W : 0)) / KW, row = y / KH;
  for (int i = 0; i < NKEYS; i++)
    if (keys[i].side == side && keys[i].row == row && col >= keys[i].col && col < keys[i].col + keys[i].w) return i;
  return -1;
}

// ---- touch on the picture -> mouse ----
static void mouse_send(void) { push(2, ms_x, ms_y, ms_z, ms_btn); }
static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

static void picture_touch(struct finger *f, int phase) {  // phase 0 down, 1 move, 2 up
  if (!touchpad) {  // direct: the finger is the mouse
    ms_x = clampi((f->x - PIC_X) / SCALE, 0, 639);
    ms_y = clampi(f->y / SCALE, 0, 479);
    int btn = rclick_armed ? 1 : 2;
    if (phase == 0) ms_btn = btn;
    if (phase == 2) {
      ms_btn = 0;
      if (rclick_armed) rclick_armed = 0, redraw_strips();
    }
    mouse_send();
    return;
  }
  // touchpad: drag moves the pointer, tap clicks, tap-and-drag drags
  if (phase == 0) {
    f->fx = f->fy = 0;
    if (jiffies - last_tap_end < 300) {
      dragging = 1;
      ms_btn = 2;
      mouse_send();
    }
    return;
  }
  if (phase == 1) {
    f->fx += f->x - f->x0;
    f->fy += f->y - f->y0;
    f->x0 = f->x, f->y0 = f->y;
    int dx = f->fx / 4, dy = f->fy / 4;
    f->fx -= dx * 4, f->fy -= dy * 4;
    if (dx || dy) {
      ms_x = clampi(ms_x + dx, 0, 639);
      ms_y = clampi(ms_y + dy, 0, 479);
      mouse_send();
    }
    return;
  }
  if (dragging) {
    dragging = 0;
    ms_btn = 0;
    mouse_send();
  } else if (!f->moved && jiffies - f->t0 < 300) {
    ms_btn = rclick_armed ? 1 : 2;
    mouse_send();
    ms_btn = 0;
    mouse_send();
    if (rclick_armed) rclick_armed = 0, redraw_strips();
    last_tap_end = jiffies;
  }
}

// ---- lock ----
static void lock_now(void) {
  locked = 1;
  power_menu = 0;
  for (int i = 0; i < NKEYS; i++)
    if (pressed[i]) key_up(i);
  for (int i = 0; i < 10; i++) fingers[i].active = 0;
  if (ms_btn) ms_btn = 0, mouse_send();
  screen_blank = 1;
  if (fb) screen_fill(0, 0, LS_W, LS_H, 0x000000);
  if (plat->screen_power) plat->screen_power(0);
}

static void wake(void) {
  if (plat->screen_power) plat->screen_power(1);
  screen_blank = 0;
  last_input = jiffies;
  redraw_strips();
  screen_redraw_all();  // from what the panel showed, even if HolyC is stuck
}

static void unlock(void) {
  locked = 0;
  last_input = jiffies;
  redraw_strips();
}

static int abs_diff(int a, int b) { return a > b ? a - b : b - a; }

// ---- inputs from the platform drivers ----
void ui_touch(int id, int down, int x, int y) {
  if (id < 0 || id >= 10) return;
  struct finger *f = &fingers[id];
  last_input = jiffies;
  if (screen_blank) return;  // touches with the screen off do nothing
  if (down && !f->active) {
    *f = (struct finger){1, 0, -1, x, y, x, y, jiffies, 0, 0, 0};
    if (power_menu) {
      f->zone = 4;
    } else if (locked) {
      f->zone = 3;
    } else if (x >= PIC_X && x < PIC_X + PIC_W) {
      f->zone = 2;
      picture_touch(f, 0);
    } else if ((f->key = key_at(x, y)) >= 0) {
      f->zone = 1;
      key_down(f->key);
    }
    return;
  }
  if (!f->active) return;
  if (down) {
    if (abs_diff(x, f->x0) > 30 || abs_diff(y, f->y0) > 30) f->moved = 1;
    f->x = x, f->y = y;
    if (f->zone == 2) picture_touch(f, 1);
    if (f->zone == 3 && f->y0 - y > 400) {  // swipe up far enough
      f->zone = 0;  // the rest of this swipe is ignored, not typed on the keyboard
      unlock();
    }
    return;
  }
  f->active = 0;  // finger lifted
  if (f->zone == 1) key_up(f->key);
  if (f->zone == 2) picture_touch(f, 2);
  if (f->zone == 4 && !f->moved) {
    int right = f->x >= LS_W - STRIP_W, left = f->x < STRIP_W, lower = f->y >= LS_H / 2;
    int item = left ? (lower ? 1 : 0) : right ? (lower ? 3 : 2) : -1;
    if (item == 0) power_off(0);
    if (item == 1) reboot(REBOOT_NORMAL);
    if (item == 2) reboot(REBOOT_DOWNLOAD);  // to flash something else with Odin
    if (item == 3) power_menu = 0, redraw_strips();
  }
}

void ui_buttons(unsigned down) {
  unsigned pressed_now = down & ~last_buttons, released = last_buttons & ~down;
  last_buttons = down;
  if (pressed_now) last_input = jiffies;
  if (pressed_now & BTN_POWER) power_down_at = jiffies;
  if (released & BTN_POWER) {
    if (power_down_at && !power_menu) {  // a short press: lock, or wake to the lock screen
      if (screen_blank) wake();
      else lock_now();
    }
    power_down_at = 0;
  }
  if (screen_blank || locked) return;
  if (pressed_now & BTN_VOLUP) ms_z -= 1, mouse_send();    // volume keys scroll, like a mouse wheel
  if (pressed_now & BTN_VOLDOWN) ms_z += 1, mouse_send();
  if (pressed_now & BTN_BIXBY) touchpad = !touchpad, redraw_strips();
}

void ui_pc_key(int sc, int down) {  // QEMU: a real keyboard, for development
  last_input = jiffies;
  if (sc == SC_SHIFT || sc == 0x36) pc_shift = down;
  if (sc == SC_CTRL) pc_ctrl = down;
  if (sc == SC_ALT) pc_alt = down;
  send_sc(sc == 0x36 ? SC_SHIFT : sc, !down);
}

void ui_poll(void) {
  if (power_down_at && !screen_blank && jiffies - power_down_at > 1500) {  // long press: power menu
    power_down_at = 0;
    power_menu = 1;
    redraw_strips();
  }
  if (repeat_key >= 0 && pressed[repeat_key] && jiffies >= repeat_at) {
    const struct key *k = &keys[repeat_key];
    send_sc(fn && k->fn_sc ? k->fn_sc : k->sc, 0);
    repeat_at = jiffies + 50;
  }
  if (!screen_blank && !locked && jiffies - last_input > AUTO_LOCK_SECONDS * 1000ul) lock_now();
  if (locked && !screen_blank && jiffies - last_input > 15000) lock_now();  // lock screen times out
  // Ctrl+Alt+C with HolyC stuck in a loop: nobody is taking events, so break in.
  if (rescue && ui_events_pending && jiffies - ui_last_delivery > 500) {
    rescue = 0;
    pending_interrupt = 1;
  }
  if (rescue && !ui_events_pending) rescue = 0;
}

void ui_init(void) {
  last_input = jiffies;
  console_off();  // from here the screen is the keyboard and, soon, TempleOS
  redraw_strips();
  mouse_send();  // the pointer starts in the middle, as on a PC
  if (fb) {
    screen_fill(PIC_X, 0, PIC_W, LS_H, C(BLACK));
    draw_text_center(PIC_X, PIC_W, LS_H / 2 - 24, 6, C(WHITE), "TempleOS");
  }
}

// Snd(): which note TempleOS is playing (0 = silence).  The phone's speakers
// have no driver yet, so for now this is only remembered.
static volatile double snd_hz;
void ui_sound(int on, double hz) { snd_hz = on ? hz : 0; }
