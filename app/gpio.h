#ifndef _GPIO_H_
#define _GPIO_H_

#include "stc8h.h"

#define XXD P03
#define GZD P04 
#define DJSD P52

#define G_EN P14
#define GSM_VDD_EN P15

void gpio_init();
int gpio_get_pin(int port, int pin);

#endif