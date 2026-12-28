#include <assert.h>
#include <stdio.h>
#include "../msc_disk.c"

Mode mode;
bool upload_begin(void) { return true; }
bool upload_sync(void) { return true; }
uint32_t upload_capacity(void) { return 8192; }
int32_t upload_io(uint32_t l, uint32_t o, void *p, uint32_t n, bool w) { return n; }

static FSIZE_t size;
static bool short_read;
static FRESULT failure;
static int max_speed;
FRESULT f_mount(FATFS *fs, const TCHAR *path, BYTE opt) {
  return speed > max_speed ? failure : FR_OK;
}
FRESULT f_open(FIL *fp, const TCHAR *path, BYTE mode) {
  assert(mode == FA_READ && !strcmp(path, "disc.iso"));
  fp->obj.objsize = size;
  return size ? FR_OK : FR_NO_FILE;
}
FRESULT f_close(FIL *fp) { return FR_OK; }
FRESULT f_lseek(FIL *fp, FSIZE_t pos) { fp->fptr = pos; return FR_OK; }
FRESULT f_read(FIL *fp, void *buf, UINT len, UINT *count) {
  *count = len - short_read;
  memset(buf, fp->fptr >> 32, *count);
  fp->fptr += *count;
  return FR_OK;
}

int main(void) {
  uint8_t data[2048], cmd[16] = {0x46};
  uint32_t n;
  uint16_t sector;
  failure = FR_NOT_READY;
  assert(!mount_disc() && !strcmp(disc_state(), "SD INIT FAIL") && speed == 400000);
  failure = FR_NO_FILESYSTEM;
  assert(!mount_disc() && !strcmp(disc_state(), "NO FAT VOLUME"));
  failure = FR_DISK_ERR;
  assert(!mount_disc() && !strcmp(disc_state(), "MOUNT ERR 1"));
  max_speed = 4000000;
  assert(!mount_disc() && !tud_msc_test_unit_ready_cb(0) && asc == 0x3a);
  assert(!strcmp(disc_state(), "NO DISC.ISO"));
  size = 2049;
  assert(!mount_disc());
  size = (1ULL << 32) + 2048;
  assert(mount_disc() && speed == 4000000);
  tud_msc_capacity_cb(0, &n, &sector);
  assert(n == 2097153 && sector == 2048);
  assert(tud_msc_scsi_cb(0, cmd, data, sizeof data) == 8 && data[7] == 0x10);
  cmd[0] = 0x43;
  assert(tud_msc_scsi_cb(0, cmd, data, sizeof data) == 20);
  assert(data[17] == 0x20 && data[19] == 1);
  assert(tud_msc_read10_cb(0, n-2, 0, data, 2048) == 2048 && data[0] == 0);
  assert(tud_msc_read10_cb(0, n-1, 0, data, 2048) == 2048 && data[0] == 1);
  assert(tud_msc_read10_cb(0, n-1, 500, data, 1548) == 1548 && iso.fptr == size);
  assert(tud_msc_read10_cb(0, n-1, 1, data, 2048) < 0 && asc == 0x21);
  assert(!tud_msc_is_writable_cb(0) && tud_msc_write10_cb(0, 0, 0, data, 1) < 0);
  tud_msc_start_stop_cb(0, 0, false, true);
  assert(tud_msc_read10_cb(0, 0, 0, data, 1) < 0 && asc == 0x3a);
  tud_msc_start_stop_cb(0, 0, true, true);
  short_read = true;
  assert(tud_msc_read10_cb(0, 0, 0, data, 2048) < 0 && asc == 0x11);
  mode = COMPAT;
  assert(pico_device_type() == 5 && !tud_msc_is_writable_cb(0));
  mode = UPLOAD;
  assert(mount_disc() && pico_device_type() == 0);
  tud_msc_capacity_cb(0, &n, &sector);
  assert(n == 8192 && sector == 512 && tud_msc_is_writable_cb(0));
  assert(tud_msc_write10_cb(0, 0, 0, data, 512) == 512);
  tud_msc_start_stop_cb(0, 0, false, true);
  assert(finish_upload && !tud_msc_is_writable_cb(0));
  Clicks c = {0};
  for (unsigned i=0; i<1000; i+=5) {
    bool pressed = i>=100 && i<175;
    assert(click_event(&c,i,pressed) == (i==600 ? 1 : 0));
  }
  for (unsigned i=1000; i<2000; i+=5) {
    bool pressed = (i>=1100 && i<1180) || (i>=1320 && i<1410);
    assert(click_event(&c,i,pressed) == (i==1435 ? 2 : 0));
  }
  puts("Disc, mode and click tests passed");
}
