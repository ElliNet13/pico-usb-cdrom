#include "pico/stdlib.h"
#include "tusb.h"

bool mount_disc(void);

int main(void) {
  gpio_init(PICO_DEFAULT_LED_PIN);
  gpio_set_dir(PICO_DEFAULT_LED_PIN, GPIO_OUT);
  bool ready = mount_disc();
  gpio_put(PICO_DEFAULT_LED_PIN, ready);
  tusb_init();
  while (true) {
    tud_task();
    if (!ready) gpio_put(PICO_DEFAULT_LED_PIN, (time_us_64() / 250000) & 1);
  }
}
