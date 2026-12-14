#ifndef _TIMED_RELAY_H_
#define _TIMED_RELAY_H_

#include "defines.h"

void timed_relay_start();
void timed_relay_start_remote(uint16_t minutes);
void timed_relay_stop(uint8_t clear);
void timed_relay_add_time(int value);
void timed_relay_sub_time(int value);
uint8_t timed_relay_rem_time();
uint16_t timed_relay_remaining_seconds(void);

#endif