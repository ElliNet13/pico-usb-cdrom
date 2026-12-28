#pragma once
#include <stdbool.h>
#include <stdint.h>

bool mount_disc(void);
uint32_t disc_sectors(void);
const char *disc_state(void);
bool take_read_activity(void);
void display_init(void);
void display_update(bool connected, bool reading);
