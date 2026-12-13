#include "relay.h"
#include "task.h"
#include "stc8h.h"
#include "defines.h"
#include "gpio.h"

void* relay_timeout = NULL;
uint8_t urelay_closed = 0;

void relay_callback(void* param) {
	BI = 0;
	FI = 0;
	
	relay_timeout = NULL;
	UNUSED(param);
}

void relay_close() {
	FI = 0;
	BI = 1;
	GZD = 0;
	urelay_closed = 1;
	
	if (relay_timeout) {
		task_refresh(relay_timeout);
	} else {
		relay_timeout = task_add(1000, 0, relay_callback, NULL);
	}
}

void relay_open() {
	FI = 1;
	BI = 0;
	GZD = 1;
	urelay_closed = 0;
	
	if (relay_timeout) {
		task_refresh(relay_timeout);
	} else {
		relay_timeout = task_add(1000, 0, relay_callback, NULL);
	}
}

uint8_t relay_closed() {
	return urelay_closed;
}