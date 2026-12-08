#include "gpio.h"
#include "stc8h.h"

typedef int (*gpio_getter)(int pin);
typedef void (*gpio_setter)(int pin, int set);

int p0_getter(int pin) {
	return P0 & pin;
}

int p1_getter(int pin) {
	return P1 & pin;
}

int p2_getter(int pin) {
	return P2 & pin;
}

int p3_getter(int pin) {
	return P3 & pin;
}

int p4_getter(int pin) {
	return P4 & pin;
}

int p5_getter(int pin) {
	return P5 & pin;
}

void p0_setter(int pin, int set) {
	if (set) {
		P0 |= pin;
	} else {
		P0 &= ~pin;
	}
}

void p1_setter(int pin, int set) {
	if (set) {
		P1 |= pin;
	} else {
		P1 &= ~pin;
	}
}

void p2_setter(int pin, int set) {
	if (set) {
		P2 |= pin;
	} else {
		P2 &= ~pin;
	}
}

void p3_setter(int pin, int set) {
	if (set) {
		P3 |= pin;
	} else {
		P3 &= ~pin;
	}
}

void p4_setter(int pin, int set) {
	if (set) {
		P4 |= pin;
	} else {
		P4 &= ~pin;
	}
}

void p5_setter(int pin, int set) {
	if (set) {
		P5 |= pin;
	} else {
		P5 &= ~pin;
	}
}

gpio_getter getters[] = { p0_getter, p1_getter, p2_getter, p3_getter, p4_getter, p5_getter};
gpio_setter setters[] = { p0_setter, p1_setter, p2_setter, p3_setter, p4_setter, p5_setter};

int gpio_get_pin(int port, int pin) {
	return getters[port](pin);
}

//void gpio_set_pin(int port, int pin, int set) {
//	setters[port](pin, set);
//}