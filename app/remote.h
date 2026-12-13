#ifndef _REMOTE_H_
#define _REMOTE_H_

#include "defines.h"

void remote_init();
void remote_check();
void remote_blink(uint8_t on);
void remote_study(uint8_t on);
uint8_t remote_studying();

#endif