#ifndef _GPIO_H_
#define _GPIO_H_

#include "stc8h.h"

#define XXD 	P03
#define GZD		P04
#define DJSD  P52


#define SK1 	P50
#define SK2		P51
#define SK3		P35
#define SK4		P36

int gpio_get_pin(int port, int pin);

#endif