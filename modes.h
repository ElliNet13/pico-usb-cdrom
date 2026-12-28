#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef enum { NORMAL, COMPAT, UPLOAD } Mode;
extern Mode mode;
extern bool finish_upload;

bool upload_begin(void);
bool upload_sync(void);
const char *upload_finish(void);
uint32_t upload_capacity(void);
int32_t upload_io(uint32_t lba, uint32_t offset, void *buf, uint32_t n, bool write);
void display_message(const char *message);

typedef struct {
  uint32_t changed, released;
  bool sample, down, pending;
} Clicks;

// Return a gesture only on a debounced release, after double-click ambiguity.
static inline unsigned click_event(Clicks *c, uint32_t now, bool pressed) {
  if (pressed != c->sample) {
    c->sample = pressed;
    c->changed = now;
  }
  if (c->down != pressed && now - c->changed >= 25) {
    c->down = pressed;
    if (!pressed) {
      if (c->pending) {
        c->pending = false;
        return 2;
      }
      c->pending = true;
      c->released = now;
    }
  }
  if (c->pending && !pressed && !c->down && now - c->released >= 400) {
    c->pending = false;
    return 1;
  }
  return 0;
}
