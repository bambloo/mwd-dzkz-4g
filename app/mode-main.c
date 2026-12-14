#include "mode.h"
#include "task.h"
#include "defines.h"
#include "ledseg.h"
#include "display.h"
#include "remote.h"
#include "gpio.h"
#include "param.h"
#include "timed-relay.h"

void main_mode_clear() {
	display_enable(0);
}

void mode_main_init(int enter, int param) {
	if (!enter) {
		main_mode_clear();
		return;
	}
	add_key(0, 1, 0, KEYVAL_KEY1);
	add_key(5, 3, 0, KEYVAL_KEY2);
	add_key(0, 5, 0, KEYVAL_KEY3);
	add_key(0, 6, 0, KEYVAL_KEY4);
	
	timed_relay_stop(1);
	
	UNUSED(param);
}

uint8_t study_key_count = 0;
uint8_t pre_studying = 0;
uint8_t acc_counter = 0;

void mode_main_key(int key, int event) {
	if (event == KEY_UP) {
		if (key == KEYVAL_KEY1) {
			if (pre_studying) {
				remote_study(1);
				pre_studying = 0;
			} else if (remote_studying()) {
				remote_study(0);
				remote_blink(0);
			} else {
				timed_relay_start();
			}
		}
		if (key == KEYVAL_KEY2) {
			if (acc_counter < 19) {
				acc_counter++;
			}
			timed_relay_add_time(acc_counter);
		}
		if (key == KEYVAL_KEY3) {
			if (acc_counter < 19) {
				acc_counter++;
			}
			timed_relay_sub_time(acc_counter);
		}
		if (key == KEYVAL_KEY4) {
			timed_relay_stop(1);
		}
	} else if (event == KEY_LONG){
		if (key == KEYVAL_KEY1) {
			if (remote_studying() || pre_studying) {
				return;
			}
			if (++study_key_count >= 35) {
				pre_studying = 1;
				study_key_count = 0;
				remote_blink(1);
			}
		}
		if (key == KEYVAL_KEY2) {
			if (acc_counter < 19) {
				acc_counter++;
			}
			timed_relay_add_time(acc_counter);
		}
		if (key == KEYVAL_KEY3) {
			if (acc_counter < 19) {
				acc_counter++;
			}
			timed_relay_sub_time(acc_counter);
		}
	} else {
		acc_counter = 0;
	}
}