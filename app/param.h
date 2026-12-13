#ifndef _PARAM_H_
#define _PARAM_H_

#include "defines.h"

void param_load();

void param_set_remote_addr(uint32_t addr);
void param_set_curr(uint8_t b);

uint32_t param_get_remote_addr();
uint8_t param_get_curr();

extern uint8_t global_error;
#endif