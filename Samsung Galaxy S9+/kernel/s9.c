// s9.c - the Samsung Galaxy S9+ (SM-G965F, "star2lte", Exynos 9810).
//
// Sources for every address here: Samsung's Exynos 9810 kernel (LineageOS
// android_kernel_samsung_exynos9810, star2lte device trees and drivers), the
// mainline Linux exynos9810 device tree, and uniLoader's starlte board file.
// None of it has been tried on a phone by the author: see README "Not tested".
#include <string.h>

#include "kernel.h"

// ---- display: the bootloader's framebuffer, scanned out by DECON_F -------
#define DECON_F 0x16030000ul
#define HW_SW_TRIG_CONTROL 0x70  // decon_reg.h: HW_TRIG_EN | SW_TRIG... (0x1281 per uniLoader)
#define HW_TRIG_MASK_DECON (1u << 4)
#define FRAMEBUFFER 0xCC000000ul

// ---- GPIO --------------------------------------------------------------
// pinctrl-exynos.c (exynos9810_pin_banks0/6): banks are CON +0, DAT +4, PUD +8
#define ALIVE 0x14050000ul
#define GPA0 (ALIVE + 0x20)  // volume up gpa0-3, volume down gpa0-4, Bixby gpa0-6
#define GPA1 (ALIVE + 0x40)  // touch interrupt gpa1-0 (active low)
#define GPA2 (ALIVE + 0x60)  // power gpa2-4
#define GPP1 (0x10430000ul + 0x20)  // PERIC0: touch I2C SCL gpp1-4, SDA gpp1-5

// ---- PMU: reboot and power off (exynos-reboot.c, sec_reboot.c, sec_ext.h)
#define PMU 0x14060000ul
#define SWRESET 0x0400
#define INFORM2 0x0808
#define INFORM3 0x080C
#define SYSIP_DAT0 0x0810
#define PS_HOLD_CONTROL 0x330C

// Touch calibration knobs: the controller reports 0..max on each axis, which
// the vendor driver maps onto the 1440x2960 panel as is.  Flip these if taps
// land mirrored.
#define TOUCH_FLIP_X 0
#define TOUCH_FLIP_Y 0

static void pin_config(uint64_t bank, int pin, uint32_t func, uint32_t pud) {
  uint32_t c = mmio_r32(bank);
  c = (c & ~(0xFu << (pin * 4))) | (func << (pin * 4));
  mmio_w32(bank, c);
  uint32_t p = mmio_r32(bank + 8);
  p = (p & ~(0xFu << (pin * 4))) | (pud << (pin * 4));
  mmio_w32(bank + 8, p);
}
static int pin_get(uint64_t bank, int pin) { return (int)(mmio_r32(bank + 4) >> pin) & 1; }

// ---------------------------------------------------------------- I2C (bit-banged)
// The S6SY761 touch controller ("sec_ts") is at 0x48 on HSI2C_10; we drive the
// same two pins by hand, which needs no clocks or USI set-up.  Open drain:
// a line is pulled low by making it an output (DAT latch 0), released by
// making it an input, and the board's pull-ups raise it.
#define SCL 4
#define SDA 5
#define TS_ADDR 0x48
static void line(int pin, int high) {
  uint32_t c = mmio_r32(GPP1);
  c = (c & ~(0xFu << (pin * 4))) | ((high ? 0u : 1u) << (pin * 4));
  mmio_w32(GPP1, c);
}
static void i2c_wait(void) { delay_us(2); }
static int scl_high(void) {  // release SCL and let the device stretch the clock
  line(SCL, 1);
  for (int i = 0; i < 500; i++) {
    if (pin_get(GPP1, SCL)) return 1;
    delay_us(2);
  }
  return 0;
}
static void i2c_start(void) {
  line(SDA, 1);
  scl_high();
  i2c_wait();
  line(SDA, 0);
  i2c_wait();
  line(SCL, 0);
  i2c_wait();
}
static void i2c_stop(void) {
  line(SDA, 0);
  i2c_wait();
  scl_high();
  i2c_wait();
  line(SDA, 1);
  i2c_wait();
}
static int i2c_wbyte(uint8_t b) {
  for (int i = 7; i >= 0; i--) {
    line(SDA, (b >> i) & 1);
    i2c_wait();
    scl_high();
    i2c_wait();
    line(SCL, 0);
  }
  line(SDA, 1);
  i2c_wait();
  scl_high();
  i2c_wait();
  int ack = !pin_get(GPP1, SDA);
  line(SCL, 0);
  i2c_wait();
  return ack;
}
static uint8_t i2c_rbyte(int ack) {
  uint8_t b = 0;
  line(SDA, 1);
  for (int i = 0; i < 8; i++) {
    i2c_wait();
    scl_high();
    i2c_wait();
    b = (uint8_t)(b << 1 | pin_get(GPP1, SDA));
    line(SCL, 0);
  }
  line(SDA, !ack);
  i2c_wait();
  scl_high();
  i2c_wait();
  line(SCL, 0);
  line(SDA, 1);
  return b;
}
static int ts_write(uint8_t reg, const uint8_t *d, int n) {
  i2c_start();
  int ok = i2c_wbyte(TS_ADDR << 1) && i2c_wbyte(reg);
  for (int i = 0; ok && i < n; i++) ok = i2c_wbyte(d[i]);
  i2c_stop();
  return ok;
}
static int ts_read(uint8_t reg, uint8_t *d, int n) {
  i2c_start();
  int ok = i2c_wbyte(TS_ADDR << 1) && i2c_wbyte(reg);
  if (ok) {
    i2c_start();  // repeated start
    ok = i2c_wbyte(TS_ADDR << 1 | 1);
    for (int i = 0; ok && i < n; i++) d[i] = i2c_rbyte(i < n - 1);
  }
  i2c_stop();
  return ok;
}

// ---------------------------------------------------------------- touchscreen
static int ts_ok, ts_max_x = 4095, ts_max_y = 4095;
static struct {
  int down, x, y;
} fingers[10];

static void ts_init(void) {
  mmio_w32(GPP1 + 4, mmio_r32(GPP1 + 4) & ~(3u << SCL));  // output latches low
  pin_config(GPP1, SCL, 0, 0);
  pin_config(GPP1, SDA, 0, 0);
  pin_config(GPA1, 0, 0, 0);  // interrupt line as an input
  for (int i = 0; i < 9 && !pin_get(GPP1, SDA); i++) {  // free a stuck bus
    line(SCL, 0);
    delay_us(5);
    scl_high();
    delay_us(5);
  }
  i2c_stop();
  uint8_t status = 0;
  if (!ts_write(0x12, NULL, 0)) {  // SEC_TS_CMD_SW_RESET
    kputs("touch: no answer at 0x48 (is it powered?)\n");
    return;
  }
  uint8_t ev[8];
  for (int i = 0; i < 50; i++) {  // wait for the boot-complete status event
    delay_us(20000);
    if (ts_read(0x60, ev, 8) && ((ev[0] >> 2) & 0xF) == 2 && ev[1] == 0x00) break;
  }
  ts_read(0x55, &status, 1);  // SEC_TS_READ_BOOT_STATUS: 0x20 = application running
  uint8_t info[11] = {0};
  if (ts_read(0x23, info, 11)) {  // SEC_TS_READ_PANEL_INFO: X and Y resolution
    int rx = info[0] << 8 | info[1], ry = info[2] << 8 | info[3];
    if (rx > 0) ts_max_x = rx - 1;
    if (ry > 0) ts_max_y = ry - 1;
  }
  ts_write(0x62, NULL, 0);  // clear event stack
  uint8_t func[2] = {0x61, 0x00};  // touch | palm | wet (the driver's defaults)
  ts_write(0x30, func, 2);
  ts_ok = ts_write(0x10, NULL, 0);  // SENSE_ON
  kprintf("touch: status %02x, %dx%d, %s\n", status, ts_max_x + 1, ts_max_y + 1, ts_ok ? "on" : "failed");
}

static void ts_event(const uint8_t *e) {
  if ((e[0] & 3) != 0) return;  // only coordinate events
  int tid = ((e[0] >> 2) & 0xF) - 1, action = e[0] >> 6;
  if (tid < 0 || tid >= 10) return;
  int x = e[1] << 4 | e[3] >> 4, y = e[2] << 4 | (e[3] & 0xF);
  if (TOUCH_FLIP_X) x = ts_max_x - x;
  if (TOUCH_FLIP_Y) y = ts_max_y - y;
  int px = x * FB_W / (ts_max_x + 1), py = y * FB_H / (ts_max_y + 1);
  fingers[tid].down = action == 1 || action == 2;
  ui_touch(tid, fingers[tid].down, py, FB_W - 1 - px);  // portrait panel -> landscape
}

static void ts_poll(void) {
  if (!ts_ok) return;
  // The controller pulls its interrupt line low while it has events.  We
  // also look every 50 ms regardless, in case that pin reads otherwise.
  int idle_check = jiffies % 50 < 10;
  for (int rounds = 0; rounds < 4 && (!pin_get(GPA1, 0) || (idle_check && !rounds)); rounds++) {
    uint8_t ev[32][8];
    if (!ts_read(0x60, ev[0], 8) || !ev[0][0]) return;
    int left = ev[0][7] & 0x3F;
    if (left > 31) {
      ts_write(0x62, NULL, 0);
      for (int i = 0; i < 10; i++)
        if (fingers[i].down) fingers[i].down = 0, ui_touch(i, 0, 0, 0);
      return;
    }
    if (left && !ts_read(0x61, ev[1], 8 * left)) left = 0;
    for (int i = 0; i <= left; i++) ts_event(ev[i]);
  }
}

// ---------------------------------------------------------------- buttons
static void s9_poll_input(void) {
  unsigned b = 0;
  if (!pin_get(GPA2, 4)) b |= BTN_POWER;
  if (!pin_get(GPA0, 3)) b |= BTN_VOLUP;
  if (!pin_get(GPA0, 4)) b |= BTN_VOLDOWN;
  if (!pin_get(GPA0, 6)) b |= BTN_BIXBY;
  ui_buttons(b);
  ts_poll();
}

static void s9_init(void) {
  // keys: inputs with pull-ups (mainline exynos9810-starlte.dts)
  pin_config(GPA2, 4, 0, 3);
  pin_config(GPA0, 3, 0, 3);
  pin_config(GPA0, 4, 0, 3);
  pin_config(GPA0, 6, 0, 3);
}

static uint32_t *s9_framebuffer(void) {
  mmio_w32(DECON_F + HW_SW_TRIG_CONTROL, 0x1281);  // keep scanning RAM out (uniLoader)
  return (uint32_t *)FRAMEBUFFER;
}

static void s9_screen_power(int on) {
  // AMOLED: black pixels are off.  The panel keeps the last frame it got, so
  // we send it black (the caller has filled the framebuffer) and then stop
  // the transfers; waking up restarts them.
  if (on) {
    mmio_w32(DECON_F + HW_SW_TRIG_CONTROL, 0x1281);
  } else {
    delay_us(50000);
    mmio_w32(DECON_F + HW_SW_TRIG_CONTROL, 0x1281 | HW_TRIG_MASK_DECON);
  }
}

_Noreturn static void s9_reboot(int mode) {
  uint32_t reason = mode == REBOOT_RECOVERY ? 0x12345674 : mode == REBOOT_DOWNLOAD ? 0x12345671 : 0x12345670;
  mmio_w32(PMU + INFORM2, 0x12345678);  // SEC_POWER_RESET
  mmio_w32(PMU + INFORM3, reason);
  if (mode == REBOOT_RECOVERY) mmio_w32(PMU + SYSIP_DAT0, 0xFF);
  mmio_w32(PMU + SWRESET, 1);
  for (;;) __asm__ volatile("wfi");
}

_Noreturn static void s9_power_off(int code) {
  (void)code;
  mmio_w32(PMU + INFORM2, 0);  // SEC_POWER_OFF
  mmio_w32(PMU + PS_HOLD_CONTROL, mmio_r32(PMU + PS_HOLD_CONTROL) & ~(1u << 8));
  // With a charger plugged in the PMIC keeps us powered; restart instead.
  delay_us(2000000);
  s9_reboot(REBOOT_NORMAL);
}

static void s9_sound(double f) { (void)f; }  // no driver for the speakers yet: see README

const struct platform_ops s9_ops = {
    .init = s9_init,
    .putc = NULL,
    .poll_input = s9_poll_input,
    .sound = s9_sound,
    .screen_power = s9_screen_power,
    .power_off = s9_power_off,
    .reboot = s9_reboot,
    .framebuffer = s9_framebuffer,
    .rtc = NULL,
};

// The touch controller needs the timer (delays), so it starts after timer_init.
void s9_touch_init(void) { ts_init(); }
