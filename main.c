#include "pico/stdlib.h"
#include "tusb.h"
#include "status.h"
#include "hardware/spi.h"
#include <stdio.h>
#include <string.h>

// Read-only diagnostics after FatFs cannot initialize the card.
static char probe[40];
static uint8_t command(uint8_t id, uint32_t arg, uint8_t crc) {
  uint8_t packet[] = {0xff, 0x40 | id, arg >> 24, arg >> 16, arg >> 8, arg, crc};
  spi_write_blocking(spi1, packet, sizeof packet);
  uint8_t r;
  for (int i = 0; i < 12; i++) {
    spi_read_blocking(spi1, 0xff, &r, 1);
    if (!(r & 0x80)) break;
  }
  return r;
}

static void probe_card(void) {
  uint8_t buf[10];
  spi_set_baudrate(spi1, 300000);
  gpio_put(9, 1);
  spi_read_blocking(spi1, 0xff, buf, sizeof buf);
  gpio_put(9, 0);
  uint8_t reset = command(0, 0, 0x95);
  uint8_t version = command(8, 0x1aa, 0x87);
  spi_read_blocking(spi1, 0xff, buf, 4);
  uint8_t idle = 0xff;
  if (reset == 1 && version == 1 && buf[2] == 1 && buf[3] == 0xaa) {
    // Some adapters need CS held low across the CMD55/ACMD41 pair.
    for (unsigned i = 0; i < 100; i++) {
      if (command(55, 0, 0x65) > 1) break;
      idle = command(41, 0x40000000, 0x77);
      if (idle != 1) break;
      sleep_ms(10);
    }
  }
  uint8_t ocr = command(58, 0, 0xfd);
  spi_read_blocking(spi1, 0xff, buf, 4);
  gpio_put(9, 1);
  spi_read_blocking(spi1, 0xff, buf + 4, 1);
  snprintf(probe, sizeof probe, " C0 %02X C8 %02X A41 %02X OCR %02X %02X%02X%02X%02X",
           reset, version, idle, ocr, buf[0], buf[1], buf[2], buf[3]);
}

int main(void) {
  gpio_init(PICO_DEFAULT_LED_PIN);
  gpio_set_dir(PICO_DEFAULT_LED_PIN, GPIO_OUT);
  bool ready = mount_disc();
  gpio_put(PICO_DEFAULT_LED_PIN, ready);
  if (!ready && !strcmp(disc_state(), "SD INIT FAIL")) probe_card();
  display_init();
  tusb_init();
  bool sent_status = false;
  uint64_t next_update = 0, active_until = 0;
  while (true) {
    tud_task();
    if (!tud_cdc_connected()) {
      sent_status = false;
    } else if (!sent_status && tud_cdc_write_available() >= 64) {
      tud_cdc_write_str("PICO DVD ");
      tud_cdc_write_str(disc_state());
      tud_cdc_write_str(probe);
      tud_cdc_write_str("\r\n");
      tud_cdc_write_flush();
      sent_status = true;
    }
    uint64_t now = time_us_64();
    if (!ready) gpio_put(PICO_DEFAULT_LED_PIN, (now / 250000) & 1);
    if (now >= next_update) {
      next_update = now + 100000;
      if (take_read_activity()) active_until = now + 300000;
      display_update(tud_mounted(), now < active_until);
    }
  }
}
