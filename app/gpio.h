#ifndef _GPIO_H_
#define _GPIO_H_

#include "stc8h.h"

#define DJSD  P04
#define GZD		P25
#define AQXD  P35
#define XXD 	P36

#define BI 		P34
#define FI 		P33

#define SK1 	P01
#define SK2		P53
#define SK3		P05
#define SK4		P06

#define YK		P07

int gpio_get_pin(int port, int pin);

#endif