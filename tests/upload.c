// Two FatFs volumes in one process. Drive 0 is an in-memory SD card.
// Drive 1 behaves like the host OS, using only our exported block callbacks.
#include <stdio.h>
#include <assert.h>
#include "../upload.c"
#include "diskio.h"
static BYTE card[64*1024*1024], image[192*1024], result[sizeof image];
DSTATUS disk_initialize(BYTE d) { return 0; }
DSTATUS disk_status(BYTE d) { return 0; }
DRESULT disk_ioctl(BYTE d, BYTE cmd, void *ptr) {
  if (cmd == GET_SECTOR_COUNT) *(LBA_t*)ptr = d ? upload_capacity() : sizeof card/512;
  if (cmd == GET_BLOCK_SIZE) *(DWORD*)ptr = 1;
  return RES_OK;
}
DRESULT disk_read(BYTE d,BYTE *buf,LBA_t sector,UINT n) {
  if (d) return upload_io(sector,0,buf,n*512,false)<0 ? RES_ERROR : RES_OK;
  assert((sector+n)*512<=sizeof card);
  memcpy(buf,card+sector*512,n*512);
  return RES_OK;
}
DRESULT disk_write(BYTE d,const BYTE *buf,LBA_t sector,UINT n) {
  if (d) return upload_io(sector,0,(void*)buf,n*512,true)<0 ? RES_ERROR : RES_OK;
  assert((sector+n)*512<=sizeof card);
  memcpy(card+sector*512,buf,n*512);
  return RES_OK;
}
static void store(const char *name, const void *p, UINT n) {
  FIL f;
  UINT actual;
  assert(f_open(&f,name,FA_CREATE_NEW|FA_WRITE)==FR_OK);
  assert(f_write(&f,p,n,&actual)==FR_OK && actual==n);
  assert(f_close(&f)==FR_OK);
}
static void check(const char *name, const void *p, UINT n) {
  FIL f;
  UINT actual;
  assert(f_open(&f,name,FA_READ)==FR_OK && f_size(&f)==n);
  assert(f_read(&f,result,n,&actual)==FR_OK && actual==n && !memcmp(result,p,n));
  assert(f_close(&f)==FR_OK);
}
int main(void) {
  static FATFS sd, host;
  MKFS_PARM opts = {.fmt=FM_FAT|FM_SFD};
  assert(f_mkfs("0:",&opts,result,8192)==FR_OK);
  assert(f_mount(&sd,"0:",1)==FR_OK);
  store(DISC,"original",8);
  store("keep.txt","other",5);
  for(unsigned i=0;i<sizeof image;i++) image[i]=(uint8_t)(i*13);
  memcpy(image+32769,"CD001",5);
  for (int test=0; test<5; test++) {
    assert(upload_begin());
    assert(f_mount(&host,"1:",1)==FR_OK);
    if (test == 0) {
      assert(!strcmp(upload_finish(),"NO CHANGE"));
    } else {
      store("1:/info.txt","abc",3);
      store("1:/My New Disc.iso",image,test==1 ? 512 : sizeof image);
      if (test==2) store("1:/B.ISO",image,sizeof image);
      if (test==3) count=0; // simulate missing data
      if (test==4) check("1:/My New Disc.iso",image,sizeof image);
      const char *msg=upload_finish();
      assert(!strcmp(msg,test==4 ? "ISO SAVED" : test==3 ? "NO CHANGE" : "ISO REJECTED"));
    }
    assert(f_mount(NULL,"1:",0)==FR_OK);
    if(test<4) check(DISC,"original",8);
    else check(DISC,image,sizeof image);
    check("keep.txt","other",5);
    assert(f_stat(TMP,NULL)==FR_NO_FILE && f_stat(OLD,NULL)==FR_NO_FILE);
  }
  puts("Virtual FAT32 copy, replacement and rejection tests passed");
}
