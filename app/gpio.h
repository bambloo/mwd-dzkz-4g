#ifndef _GPIO_H_
#define _GPIO_H_

#include "stc8h.h"

#define AQXD  P35
#define XXD 	P36
#define DJSD  P04
#define GZD		P25

#define SK1 	P01
#define SK2		P53
#define SK3		P05
#define SK4		P06

void gpio_init();
int gpio_get_pin(int port, int pin);

#endif