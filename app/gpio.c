#include "gpio.h"
#include "intrins.h"

void gpio_init() {
}

int gpio_get_pin(int port, int pin) {
	return P5 & pin;
}