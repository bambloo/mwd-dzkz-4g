#include "mode.h"
#include "task.h"
#include "ledseg.h"
#include "detect.h"
#include "display.h"
#include "gsm.h"
#include "gpio.h"
#include "timed-relay.h"

static void init_output_pins() {
	P0 &= ~0x10;
	P0M0 |= 0x10; P0M1 &= ~0x10;  // DJSD
	
	P2 &= ~0x20;
	P2M0 |= 0x20; P2M1 &= ~0x20;  // GZD
	
	P3 &= ~0x60;
	P3M0 |= 0x60; P3M1 &= ~0x60;  // XXD AQXD
	
	P3 &= ~0x18;
	P3M0 |= 0x18; P3M1 &= ~0x18;	// EI FI

	P0 |= 0x62;
	P0M0 &= ~0x62; P0M1 &= ~0x62;	// SK1 SK3 SK4
	
	P5 |= 0x08;
	P5M0 &= ~0x08; P5M1 &= ~0x08; // SK2
	
	P0M0 &= ~0x8c; P0M1 |= 0x8c; // YK VA VB 
	    
	P1M0 &= ~0x10; P1M1 |= 0x10; // II 



	P_SW2 |= 0x80;
	
	COMEN = 0x0F;
	SEGENL = 0x7e;
	SEGENH = 0x81;
	LEDCTRL = 0x00;
	LEDCKS = 5;
}

int val = 0;

void timer_callback(void* param) {
	detect_init();
	gsm_start_status_reporting();
	ledseg_all_off(); 
	mode_switch(MODE_MAIN, 0);
	UNUSED(param);
}

void mode_setup_clear() {
	DJSD = 1;
	GZD = 1;
	XXD = 1;
	AQXD = 1;
}

void mode_setup_key(int key, int event) {
	UNUSED(key);
	UNUSED(event);
}

void mode_setup_init(int enter, int param) {
	if (!enter) {
		mode_setup_clear();
		display_enable(1);
		return;
	}
	
	timed_relay_stop(1);
	
	init_output_pins();
	ledseg_all_on();
	
	task_add(2000, 0, timer_callback, NULL);
	UNUSED(param);
}