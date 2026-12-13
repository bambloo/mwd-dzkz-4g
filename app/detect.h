#ifndef _DETECT_H_
#define _DETECT_H_

#include "defines.h"

void detect_init();
void detect_start();
void detect_stop(uint8_t clear);
void detect_togg();
void detect_display(uint8_t dis);
void detect_curr_togg();
#endif