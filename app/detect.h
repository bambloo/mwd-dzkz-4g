#ifndef _DETECT_H_
#define _DETECT_H_

#include "defines.h"

void detect_init();
void detect_start();
void detect_stop(uint8_t clear);
void detect_togg();
uint16_t detect_get_value(uint8_t channel);
int32_t detect_get_variance(uint8_t channel);
void detect_curr_togg();
#endif