#include <stdbool.h>
#include <stdint.h>
enum { SCSI_SENSE_NOT_READY = 2, SCSI_SENSE_MEDIUM_ERROR = 3, SCSI_SENSE_ILLEGAL_REQUEST = 5 };
static int asc;
static void tud_msc_set_sense(uint8_t lun, int sense, int code, int extra) {
  (void)lun; (void)sense; (void)extra;
  asc = code;
}
