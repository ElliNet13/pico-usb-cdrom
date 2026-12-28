#include <assert.h>
#include <stdio.h>
#include "../usb_descriptors.c"
Mode mode;
uint32_t disc_sectors(void) { return 1; }
const char *disc_state(void) { return "READY"; }

int main(void) {
  for (mode = NORMAL; mode <= UPLOAD; mode++) {
    const uint8_t *d = tud_descriptor_device_cb();
    const uint8_t *c = tud_descriptor_configuration_cb(0);
    assert(d[10]==0x21+mode && d[11]==1);
    assert(d[4]==(mode==NORMAL ? 0xef : 0));
    assert(c[4]==(mode==NORMAL ? 3 : 1));
    assert(c[14]==8 && c[15]==6 && c[16]==0x50);
    if (mode!=NORMAL) {
      assert(d[2]==0x10 && d[3]==1 && d[5]==0 && d[6]==0);
      assert(c[2]==32 && c[3]==0 && c[13]==2);
    }
  }
  puts("USB descriptors passed");
}
