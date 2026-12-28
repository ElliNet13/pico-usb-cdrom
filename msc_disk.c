#include <string.h>
#include <stdio.h>
#include "tusb.h"
#include "tf_card.h"
#include "ff.h"
#include "status.h"
#include "modes.h"

bool finish_upload;
unsigned char pico_device_type(void) { return mode == UPLOAD ? 0 : 5; }

#define DISK_BLOCK_SIZE 2048u
_Static_assert(sizeof(FSIZE_t) >= 8, "Enable exFAT for DVD images");

static FATFS fs;
static FIL iso;
static uint32_t blocks;
static bool ejected;
static bool activity;
static const char *state = "CHECK SD CARD";

uint32_t disc_sectors(void) { return blocks; }
const char *disc_state(void) { return ejected && blocks ? "EJECTED" : state; }
bool take_read_activity(void) {
  bool result = activity;
  activity = false;
  return result;
}

bool mount_disc(void) {
  pico_fatfs_spi_config_t config = {
    .spi_inst = spi1, .clk_slow = CLK_SLOW_DEFAULT, .clk_fast = 12500000,
    .pin_miso = 8, .pin_cs = 9, .pin_sck = 10, .pin_mosi = 11, .pullup = true
  };
  static char error[24];
  const unsigned speeds[] = {12500000, 4000000, 400000};
  for (unsigned i = 0; i < 3; ++i) {
    config.clk_fast = speeds[i];
    if (!pico_fatfs_set_spi_config(&config)) {
      state = "SPI PIN ERROR";
      return false;
    }
    sleep_ms(i ? 250 : 150);
    FRESULT result = f_mount(&fs, "", 1);
    bool mounted = result == FR_OK;
    if (mounted && mode == UPLOAD) {
      if (!upload_begin()) { state = "CHECK SD TEMP"; return false; }
      blocks = upload_capacity();
      state = "DROP ONE ISO";
      return true;
    }
    if (mounted) result = f_open(&iso, "disc.iso", FA_READ);
    if (result == FR_OK) break;
    if (result == FR_NO_FILE || result == FR_NO_PATH) {
      state = "NO DISC.ISO";
      return false;
    }
    if (i < 2) continue;
    if (result == FR_NOT_READY) state = "SD INIT FAIL";
    else if (result == FR_NO_FILESYSTEM) state = "NO FAT VOLUME";
    else {
      snprintf(error, sizeof error, "%s ERR %u", mounted ? "OPEN" : "MOUNT", (unsigned)result);
      state = error;
    }
    return false;
  }

  FSIZE_t size = f_size(&iso);
  if (!size || size % DISK_BLOCK_SIZE || size / DISK_BLOCK_SIZE > UINT32_MAX) {
    state = "BAD ISO SIZE";
    f_close(&iso);
    return false;
  }
  state = "READY";
  blocks = size / DISK_BLOCK_SIZE;
  return true;
}

bool tud_msc_test_unit_ready_cb(uint8_t lun) {
  if (blocks && !ejected) return true;
  tud_msc_set_sense(lun, SCSI_SENSE_NOT_READY, 0x3a, 0);
  return false;
}

bool tud_msc_start_stop_cb(uint8_t lun, uint8_t power, bool start, bool load_eject) {
  (void)lun;
  (void)power;
  if (mode == UPLOAD && load_eject && !start) {
    finish_upload = true;
    ejected = true;
    return true;
  }
  if (load_eject) ejected = !start;
  return true;
}

void tud_msc_inquiry_cb(uint8_t lun, uint8_t vendor_id[8],
                        uint8_t product_id[16], uint8_t product_rev[4]) {
  (void)lun;
  memcpy(vendor_id, "PICO    ", 8);
  memcpy(product_id, mode == UPLOAD ? "ISO LOADER      " : "USB DVD-ROM     ", 16);
  memcpy(product_rev, "2.0 ", 4);
}

void tud_msc_capacity_cb(uint8_t lun, uint32_t* block_count, uint16_t* block_size) {
  *block_count = tud_msc_test_unit_ready_cb(lun) ? blocks : 0;
  *block_size = mode == UPLOAD ? 512 : DISK_BLOCK_SIZE;
}

bool tud_msc_is_writable_cb(uint8_t lun) {
  (void)lun;
  return mode == UPLOAD && blocks && !ejected;
}

int32_t tud_msc_read10_cb(uint8_t lun, uint32_t lba, uint32_t offset,
                          void* buffer, uint32_t bufsize) {
  if (!tud_msc_test_unit_ready_cb(lun)) return -1;
  if (mode == UPLOAD) return upload_io(lba, offset, buffer, bufsize, false);
  FSIZE_t pos = (FSIZE_t)lba * DISK_BLOCK_SIZE + offset;
  if (pos > f_size(&iso) || bufsize > f_size(&iso) - pos) {
    tud_msc_set_sense(lun, SCSI_SENSE_ILLEGAL_REQUEST, 0x21, 0);
    return -1;
  }
  UINT read_count;
  if ((f_tell(&iso) != pos && (f_lseek(&iso, pos) != FR_OK || f_tell(&iso) != pos)) ||
      f_read(&iso, buffer, bufsize, &read_count) != FR_OK || read_count != bufsize) {
    state = "READ ERROR";
    tud_msc_set_sense(lun, SCSI_SENSE_MEDIUM_ERROR, 0x11, 0);
    return -1;
  }
  activity = true;
  state = "READY";
  return (int32_t)read_count;
}

int32_t tud_msc_write10_cb(uint8_t lun, uint32_t lba, uint32_t offset,
                           uint8_t* buffer, uint32_t bufsize) {
  if (!tud_msc_is_writable_cb(lun)) return -1;
  int32_t n = upload_io(lba, offset, buffer, bufsize, true);
  activity = n > 0;
  state = n < 0 ? "WRITE ERROR" : "EJECT TO SAVE";
  return n;
}

int32_t tud_msc_scsi_cb(uint8_t lun, uint8_t const scsi_cmd[16], void* buffer,
                        uint16_t bufsize) {
  if (mode == UPLOAD) {
    if (scsi_cmd[0] == 0x35) return upload_sync() ? 0 : -1;
    tud_msc_set_sense(lun, SCSI_SENSE_ILLEGAL_REQUEST, 0x20, 0);
    return -1;
  }
  void const* response = NULL;
  int32_t resplen = 0;
  if (scsi_cmd[0] != 0x46 && scsi_cmd[0] != 0x4A && !tud_msc_test_unit_ready_cb(lun)) return -1;

  switch (scsi_cmd[0]) {
    case 0x43: {  // READ TOC
      static uint8_t toc[20] = {
          0x00, 0x12, 0x01, 0x01, 0x00, 0x14, 0x01, 0x00, 0x00, 0x00,
          0x00, 0x00, 0x00, 0x14, 0xAA, 0x00, 0x00, 0x00, 0x00, 0x00,
      };
      toc[16] = (blocks >> 24) & 0xFF;
      toc[17] = (blocks >> 16) & 0xFF;
      toc[18] = (blocks >> 8) & 0xFF;
      toc[19] = blocks & 0xFF;
      response = toc;
      resplen = sizeof(toc);
      break;
    }
    case 0x46: {  // GET CONFIGURATION
      static uint8_t cfg[8] = {
          0x00, 0x00, 0x00, 0x04,
          0x00, 0x00, 0x00, 0x10,  // DVD-ROM
      };
      cfg[7] = blocks && !ejected ? 0x10 : 0;
      response = cfg;
      resplen = sizeof(cfg);
      break;
    }
    case 0x4A: {  // GET EVENT STATUS NOTIFICATION
      static const uint8_t evt[8] = {
          0x00, 0x06, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
      };
      response = evt;
      resplen = sizeof(evt);
      break;
    }
    case 0x51: {  // READ DISC INFORMATION
      static const uint8_t disc[34] = {
          0x00, 0x20, 0x0E, 0x01, 0x01, 0x01, 0x01, 0x00, 0x00,
          0x00, 0x00, 0x00, 0,    0,    0,    0,    0,    0,
          0,    0,    0,    0,    0,    0,    0,    0,    0,
          0,    0,    0,    0,    0,    0,    0,
      };
      response = disc;
      resplen = sizeof(disc);
      break;
    }
    default:
      tud_msc_set_sense(lun, SCSI_SENSE_ILLEGAL_REQUEST, 0x20, 0x00);
      return -1;
  }

  if (resplen > bufsize) resplen = bufsize;
  if (response && buffer && resplen > 0) memcpy(buffer, response, resplen);
  return resplen;
}
