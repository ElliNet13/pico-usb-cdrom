// A private, disposable FAT32 volume. Host sector numbers never address the SD card.
// Metadata lives in RAM. Only data clusters are staged in a new file.
#include "modes.h"
#include "ff.h"
#include <string.h>

#define TMP "PICOUP.TMP"
#define OLD "PICOOLD.BAK"
#define DISC "disc.iso"
enum { RESERVED = 32, FAT_SECTORS = 512, DATA = RESERVED + FAT_SECTORS,
       CLUSTERS = 65534, EOC = 0x0fffffff };
static uint32_t fat[65536];
static uint8_t reserved[RESERVED * 512], root[65536], copy_buf[32768];
static FIL stage;
static unsigned spc, limit;
static bool failed, opened, staged;
static const char label[] = "PICOISO    ";

// Only return bytes written this session, even if a sparse FatFs seek skipped
// uninitialized sectors. Missing ranges also invalidate an incomplete copy.
typedef struct { uint32_t lo, hi; } Range;
static Range ranges[512];
static unsigned count;

static bool covered(uint32_t a, uint32_t b) {
  for (unsigned i = 0; i < count; ++i)
    if (a >= ranges[i].lo && b <= ranges[i].hi) return true;
  return false;
}
static bool record(uint32_t a, uint32_t b) {
  for (unsigned i = 0; i < count;) {
    Range r = ranges[i];
    if (a > r.hi || b < r.lo) { ++i; continue; }
    if (r.lo < a) a = r.lo;
    if (r.hi > b) b = r.hi;
    ranges[i] = ranges[--count];
  }
  if (count == 512) return false;
  ranges[count++] = (Range){a,b};
  return true;
}

static void put16(uint8_t *p, uint32_t v) { p[0] = v; p[1] = v >> 8; }
static void put32(uint8_t *p, uint32_t v) { put16(p,v); put16(p+2,v>>16); }
static uint32_t get16(const uint8_t *p) { return p[0] | (p[1] << 8); }
static uint32_t get32(const uint8_t *p) { return get16(p) | (get16(p+2)<<16); }

uint32_t upload_capacity(void) { return DATA + CLUSTERS * spc; }

bool upload_begin(void) {
  DWORD free_clusters;
  FATFS *fs;
  if (f_getfree("", &free_clusters, &fs) != FR_OK ||
      f_stat(OLD, NULL) != FR_NO_FILE) return false;
  uint64_t sectors = (uint64_t)free_clusters * fs->csize;
  if (sectors < 8192) return false;
  sectors -= 2048; // allow room for directory growth and allocation rounding
  spc = 8;
  while (spc < 128 && sectors > (CLUSTERS - 1) * spc) spc *= 2;
  limit = 3 + (sectors / spc < CLUSTERS - 1 ? (unsigned)(sectors / spc) : CLUSTERS - 1);
  if (f_stat(TMP, NULL) != FR_NO_FILE) return false;
  opened = true;
  staged = false;
  count = 0;
  failed = false;
  memset(fat, 0, sizeof fat);
  memset(root, 0, sizeof root);
  memset(reserved, 0, sizeof reserved);
  fat[0] = 0x0ffffff8;
  fat[1] = fat[2] = EOC;
  for (unsigned i = limit; i < 65536; i++) fat[i] = 0x0ffffff7;
  memcpy(root, label, 11);
  root[11] = 8;
  uint8_t *b = reserved;
  memcpy(b, "\xeb\x58\x90" "MSDOS5.0", 11);
  put16(b+11,512); b[13]=spc; put16(b+14,RESERVED); b[16]=1; b[21]=0xf8;
  put16(b+24,63); put16(b+26,255); put32(b+32,upload_capacity());
  put32(b+36,FAT_SECTORS); put32(b+44,2); put16(b+48,1); put16(b+50,6);
  b[64]=0x80; b[66]=0x29; put32(b+67,0x5049434f);
  memcpy(b+71,label,11); memcpy(b+82,"FAT32   ",8); put16(b+510,0xaa55);
  b += 512;
  put32(b,0x41615252); put32(b+484,0x61417272); put32(b+488,limit-3);
  put32(b+492,3); put32(b+508,0xaa550000);
  put16(b+1022,0xaa55);
  memcpy(reserved+6*512,reserved,3*512);
  return true;
}

bool upload_sync(void) { return opened && !failed && (!staged || f_sync(&stage) == FR_OK); }

static bool seek_to(uint32_t pos) {
  return f_tell(&stage) == pos || (f_lseek(&stage,pos) == FR_OK && f_tell(&stage)==pos);
}

static bool transfer(uint32_t lba, unsigned off, uint8_t *p, unsigned n, bool write) {
  uint8_t *mem = NULL;
  if (lba < RESERVED) mem = reserved + lba*512;
  else if (lba < DATA) mem = (uint8_t *)fat + (lba-RESERVED)*512;
  else if (lba < DATA+spc) mem = root + (lba-DATA)*512;
  if (mem) {
    if (write) memcpy(mem+off,p,n);
    else memcpy(p,mem+off,n);
    return true;
  }
  uint32_t pos = (lba-DATA-spc)*512 + off;
  if (lba >= DATA+(limit-2)*spc || (!write && !covered(pos,pos+n))) {
    if (write) return false;
    memset(p,0,n);
    return true;
  }
  UINT done;
  if (!staged) {
    if (!write || f_open(&stage, TMP, FA_CREATE_NEW | FA_WRITE | FA_READ) != FR_OK)
      return false;
    staged = true;
  }
  if (!seek_to(pos)) return false;
  if (write) return f_write(&stage,p,n,&done)==FR_OK && done==n && record(pos,pos+n);
  return f_read(&stage,p,n,&done)==FR_OK && done==n;
}

int32_t upload_io(uint32_t lba, uint32_t offset, void *buf, uint32_t n, bool write) {
  if (!opened || failed || (uint64_t)lba*512 + offset + n > (uint64_t)upload_capacity()*512)
    return -1;
  uint32_t done = 0;
  while (done < n) {
    unsigned off = offset % 512, part = 512-off;
    if (part > n-done) part = n-done;
    if (!transfer(lba + offset/512,off,(uint8_t*)buf+done,part,write)) {
      failed = true;
      return -1;
    }
    done += part;
    offset += part;
  }
  return done;
}

// Locate one root ISO by its short alias. Require a complete contiguous chain
// on this fresh volume. Never infer completion from just a file length.
static bool candidate(uint32_t *pos, uint32_t *size) {
  unsigned found = 0;
  for (unsigned i=0; i<spc*512 && root[i]; i+=32) {
    uint8_t *e = root+i;
    if (e[0]==0xe5 || (e[11]&0x1e) || memcmp(e+8,"ISO",3)) continue;
    if (++found > 1) return false;
    unsigned first = get16(e+26) | (get16(e+20)<<16);
    *size = get32(e+28);
    unsigned bytes = spc*512;
    if (*size < 17*2048 || *size%2048 || first<3 || first>=limit) return false;
    unsigned clusters = (*size-1)/bytes+1;
    if (clusters > limit-first) return false;
    for (unsigned j=0; j<clusters; ++j) {
      unsigned next = fat[first+j]&EOC;
      if (j+1==clusters ? next<0x0ffffff8 : next!=first+j+1) return false;
    }
    *pos = (first-3)*bytes;
    if (!covered(*pos,*pos+*size)) return false;
  }
  if (!found || !seek_to(*pos+32768)) return false;
  uint8_t header[6];
  UINT done;
  return f_read(&stage,header,6,&done)==FR_OK && done==6 &&
         (!memcmp(header+1,"CD001",5) || !memcmp(header+1,"BEA01",5));
}

static bool trim_image(uint32_t pos, uint32_t size) {
  // System metadata may precede the ISO. Compact forward, never into disc.iso.
  if (pos) {
#if FF_USE_FASTSEEK
    static DWORD map[4096];
    map[0] = sizeof map / sizeof *map;
    stage.cltbl = map;
    if (f_lseek(&stage,CREATE_LINKMAP)!=FR_OK) return false;
#endif
    for (uint32_t at=0; at<size;) {
      UINT n=size-at < sizeof copy_buf ? size-at : sizeof copy_buf, done;
      if (!seek_to(pos+at) || f_read(&stage,copy_buf,n,&done)!=FR_OK || done!=n ||
          !seek_to(at) || f_write(&stage,copy_buf,n,&done)!=FR_OK || done!=n) return false;
      at+=n;
    }
  }
#if FF_USE_FASTSEEK
  stage.cltbl = NULL;
#endif
  return seek_to(size) && f_truncate(&stage)==FR_OK && upload_sync();
}

const char *upload_finish(void) {
  if (!staged) return failed ? "WRITE ERROR" : "NO CHANGE";
  if (!opened) return "CHECK SD CARD";
  uint32_t pos=0, size=0;
  bool valid = upload_sync() && candidate(&pos,&size) && trim_image(pos,size);
  opened = false;
  if (f_close(&stage)!=FR_OK) return "CHECK TMP";
  if (!valid) {
    if (f_unlink(TMP)!=FR_OK) return "CHECK TMP";
    return count ? "ISO REJECTED" : "NO CHANGE";
  }
  FRESULT old = f_rename(DISC,OLD);
  if (old!=FR_OK && old!=FR_NO_FILE) return "CHECK TMP";
  if (f_rename(TMP,DISC)!=FR_OK) {
    if (old==FR_OK) f_rename(OLD,DISC);
    return "CHECK TMP";
  }
  if (old==FR_OK && f_unlink(OLD)!=FR_OK) return "CHECK BACKUP";
  return "ISO SAVED";
}
