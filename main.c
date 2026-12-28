#include "pico/stdlib.h"
#include "tusb.h"
#include "status.h"

int main(void) {
  gpio_init(PICO_DEFAULT_LED_PIN);
  gpio_set_dir(PICO_DEFAULT_LED_PIN, GPIO_OUT);
  bool ready = mount_disc();
  gpio_put(PICO_DEFAULT_LED_PIN, ready);
  display_init();
  tusb_init();
  uint64_t next_update = 0, active_until = 0;
  while (true) {
    tud_task();
    uint64_t now = time_us_64();
    if (!ready) gpio_put(PICO_DEFAULT_LED_PIN, (now / 250000) & 1);
    if (now >= next_update) {
      next_update = now + 100000;
      if (take_read_activity()) active_until = now + 300000;
      display_update(tud_mounted(), now < active_until);
    }
  }
}
