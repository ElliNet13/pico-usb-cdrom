#include "status.h"
#include "modes.h"
#include "hardware/spi.h"
#include "pico/stdlib.h"
#include "pico/binary_info.h"
#include <stdio.h>
#include <string.h>

enum { DC = 16, CS = 17, SCK = 18, MOSI = 19, BL = 20, RESET = 21 };
bi_decl(bi_4pins_with_names(DC, "LCD DC", CS, "LCD CS", SCK, "LCD SCK", MOSI, "LCD MOSI"));
bi_decl(bi_2pins_with_names(BL, "LCD backlight", RESET, "LCD reset"));
enum { BG = 0x08e4, WHITE = 0xffff, MINT = 0x4f59, GOLD = 0xfe48, GREY = 0x9d36 };

static void command(uint8_t cmd, const uint8_t *args, size_t length) {
  gpio_put(CS, 0);
  gpio_put(DC, 0);
  spi_write_blocking(spi0, &cmd, 1);
  gpio_put(DC, 1);
  if (length) spi_write_blocking(spi0, args, length);
  gpio_put(CS, 1);
}

static void window(unsigned x, unsigned y, unsigned w, unsigned h) {
  unsigned end = x + w - 1;
  command(0x2a, (uint8_t[]){x >> 8, x, end >> 8, end}, 4);
  command(0x2b, (uint8_t[]){0, y, 0, y + h - 1}, 4);
  command(0x2c, NULL, 0);
  gpio_put(CS, 0);
}

// Five columns per glyph, least significant bit at the top.
static const uint8_t font[][5] = {
  {62,81,73,69,62},{0,66,127,64,0},{66,97,81,73,70},{33,65,69,75,49},
  {24,20,18,127,16},{39,69,69,69,57},{60,74,73,73,48},{1,113,9,5,3},
  {54,73,73,73,54},{6,73,73,41,30},
  {126,9,9,9,126},{127,73,73,73,54},{62,65,65,65,34},{127,65,65,34,28},
  {127,73,73,73,65},{127,9,9,9,1},{62,65,73,73,122},{127,8,8,8,127},
  {0,65,127,65,0},{32,64,65,63,1},{127,8,20,34,65},{127,64,64,64,64},
  {127,2,12,2,127},{127,4,8,16,127},{62,65,65,65,62},{127,9,9,9,6},
  {62,65,81,33,94},{127,9,25,41,70},{70,73,73,73,49},{1,1,127,1,1},
  {63,64,64,64,63},{31,32,64,32,31},{127,32,24,32,127},{99,20,8,20,99},
  {7,8,112,8,7},{97,81,73,69,67},{0,96,96,0,0},{8,8,8,8,8},{0}
};
static uint8_t row[640];

static void text(unsigned x, unsigned y, unsigned chars, unsigned scale,
                 uint16_t color, const char *s) {
  unsigned width = chars * 6 * scale;
  if (x + width > 320 || y + 7 * scale > 240) return;
  window(x, y, width, scale * 7);
  size_t len = strlen(s);
  for (unsigned bit = 0; bit < 7; ++bit) {
    unsigned n = 0;
    for (unsigned i = 0; i < chars; ++i) {
      char c = i < len ? s[i] : ' ';
      int glyph = c >= 'A' && c <= 'Z' ? c - 'A' + 10 :
                  c >= '0' && c <= '9' ? c - '0' :
                  c == '.' ? 36 : c == '-' ? 37 : 38;
      for (unsigned col = 0; col < 6; ++col) {
        uint16_t pixel = col < 5 && (font[glyph][col] & (1u << bit)) ? color : BG;
        for (unsigned k = 0; k < scale; ++k) {
          row[n++] = pixel >> 8;
          row[n++] = (uint8_t)pixel;
        }
      }
    }
    for (unsigned k = 0; k < scale; ++k) spi_write_blocking(spi0, row, n);
  }
  gpio_put(CS, 1);
}

void display_init(void) {
  spi_init(spi0, 25000000);
  gpio_set_function(SCK, GPIO_FUNC_SPI);
  gpio_set_function(MOSI, GPIO_FUNC_SPI);
  const uint pins[] = {CS, DC, BL, RESET};
  for (unsigned i = 0; i < 4; ++i) {
    gpio_init(pins[i]);
    gpio_put(pins[i], pins[i] == CS);
    gpio_set_dir(pins[i], GPIO_OUT);
  }
  sleep_ms(5);
  gpio_put(RESET, 1);
  sleep_ms(120);
  command(0x01, NULL, 0);
  sleep_ms(150);
  command(0x11, NULL, 0);
  sleep_ms(120);
  command(0x3a, (uint8_t[]){0x55}, 1); // RGB565
  command(0x36, (uint8_t[]){0x70}, 1); // Landscape, 320 x 240
  command(0x21, NULL, 0);
  window(0, 0, 320, 240);
  for (int i = 0; i < 640; i += 2) {
    row[i] = BG >> 8;
    row[i + 1] = (uint8_t)BG;
  }
  for (int y = 0; y < 240; ++y) spi_write_blocking(spi0, row, sizeof row);
  gpio_put(CS, 1);
  text(16, 18, 22, 2, MINT, mode == UPLOAD ? "PICOISO" : mode == COMPAT ? "WIN98 DVD ONLY" : "USB DVD-ROM");
  text(16, 60, 8, 5, WHITE, "DISC.ISO");
  uint32_t sectors = disc_sectors();
  char size[24];
  snprintf(size, sizeof size, "%lu KIB", (unsigned long)sectors * 2);
  if (sectors >= 512)
    snprintf(size, sizeof size, "%lu MIB", (unsigned long)(sectors / 512));
  text(16, 111, 20, 2, GREY, sectors ? size : "NO MEDIA");
  if (mode == UPLOAD) text(16, 111, 20, 2, GREY, "COPY ISO THEN EJECT");
  display_update(false, false);
  command(0x29, NULL, 0);
  gpio_put(BL, 1);
}

void display_update(bool connected, bool reading) {
  static int usb = -1;
  static const char *last;
  const char *state = disc_state();
  bool ready = strcmp(state, "READY") == 0;
  if (reading && ready) state = "READING";
  if (mode == UPLOAD && reading) state = "WRITING";
  if (last != state) {
    text(16, 158, 15, 3, ready ? MINT : GOLD, state);
    last = state;
  }
  if (usb != connected) {
    text(16, 208, 20, 2, GREY, connected ? "USB CONNECTED" : "WAITING FOR USB");
    usb = connected;
  }
}

void display_message(const char *message) {
  text(16, 158, 15, 3, MINT, message);
  text(16, 208, 20, 2, GREY, "KEEP POWER ON");
}
