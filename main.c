#include "pico/stdlib.h"
#include "tusb.h"
#include "status.h"
#include "modes.h"
#include "hardware/watchdog.h"
#include "hardware/sync.h"
#include "hardware/structs/ioqspi.h"
#include "hardware/structs/sio.h"

Mode mode;
#define MODE_MAGIC 0x50444300u

// Sample QSPI CS from SRAM with interrupts masked (single core only).
// Based on Raspberry Pi pico-examples/picoboard/button, BSD-3-Clause.
static bool __no_inline_not_in_flash_func(bootsel_pressed)(void) {
  uint32_t flags = save_and_disable_interrupts();
  volatile uint32_t *ctrl = &ioqspi_hw->io[1].ctrl;
  uint32_t saved = *ctrl;
  *ctrl = (saved & ~IO_QSPI_GPIO_QSPI_SS_CTRL_OEOVER_BITS) |
          (GPIO_OVERRIDE_LOW << IO_QSPI_GPIO_QSPI_SS_CTRL_OEOVER_LSB);
  for (volatile unsigned i=0; i<1000; i++) {}
  bool low = !(sio_hw->gpio_hi_in & SIO_GPIO_HI_IN_QSPI_CSN_BITS);
  *ctrl = saved;
  restore_interrupts(flags);
  return low;
}

static void switch_mode(Mode next) {
  tud_disconnect();
  sleep_ms(350);
  watchdog_hw->scratch[0] = MODE_MAGIC + next;
  watchdog_reboot(0, 0, 10);
  while (true) tight_loop_contents();
}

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
  unsigned selection = watchdog_hw->scratch[0] - MODE_MAGIC;
  watchdog_hw->scratch[0] = 0;
  mode = selection <= UPLOAD ? (Mode)selection : NORMAL;
  Clicks clicks = {0};
  uint64_t poll_at = 0;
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
    if (mode == NORMAL && !tud_cdc_connected()) {
      sent_status = false;
    } else if (mode == NORMAL && !sent_status && tud_cdc_write_available() >= 64) {
      tud_cdc_write_str("PICO DVD ");
      tud_cdc_write_str(disc_state());
      tud_cdc_write_str(probe);
      tud_cdc_write_str("\r\n");
      tud_cdc_write_flush();
      sent_status = true;
    }
    uint64_t now = time_us_64();
    if (now >= poll_at) {
      poll_at = now + 5000;
      unsigned gesture = click_event(&clicks, now/1000, bootsel_pressed());
      if (mode == UPLOAD) {
        if (gesture && !ready) switch_mode(NORMAL);
        if (gesture && ready && now > active_until + 2000000 && !take_read_activity()) finish_upload = true;
        if (finish_upload) {
          // Let TinyUSB send the eject command status before disconnecting.
          uint64_t end = now + 150000;
          while (time_us_64() < end) tud_task();
          tud_disconnect();
          display_message("SAVING");
          const char *message = upload_finish();
          display_message(message);
          sleep_ms(!strcmp(message, "ISO SAVED") ? 1200 : 3500);
          switch_mode(NORMAL);
        }
      } else if (gesture) {
        switch_mode(gesture == 2 ? UPLOAD : mode == NORMAL ? COMPAT : NORMAL);
      }
    }
    if (!ready) gpio_put(PICO_DEFAULT_LED_PIN, (now / 250000) & 1);
    if (now >= next_update) {
      next_update = now + 100000;
      if (take_read_activity()) active_until = now + 300000;
      display_update(tud_mounted(), now < active_until);
    }
  }
}
