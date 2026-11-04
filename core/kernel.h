#ifndef _KERNEL_H_
#define _KERNEL_H_

#include "defines.h"

typedef unsigned long kernel_tick_t;

#define KERNEL_TICK_HZ 1000UL

void kernel_init(void);
void kernel_entry(void);


#endif