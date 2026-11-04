#include "gpio.h"
#include "intrins.h"

void gpio_init() {
	// P_SW2 = 0x10;
	P_SW2 |= 0x80;
	G_EN = 0;
	GSM_VDD_EN = 0;
	
	P0M0 |= 0x18; P0M1 &= ~0x18;
	P5M0 |= 0x04; P5M1 &= ~0x04;
	
	P1M0 |= 0x30; P1M1 &= ~0x30;
}

int gpio_get_pin(int port, int pin) {
	return P5 & pin;
}