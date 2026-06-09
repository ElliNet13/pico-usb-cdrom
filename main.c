#include <pico/stdlib.h>
#include <stdio.h>

#include "tusb.h"

int main(void) {
  stdio_init_all();

  tusb_init();

  while (true)
  {
    tud_task();
    sleep_ms(1);
  }
}
