#include "remote.h"
#include "defines.h"
#include "stc8h.h"
#include "detect.h"
#include "uart.h"
#include "task.h"
#include "gpio.h"
#include "param.h"
#include "timed-relay.h"

uint16_t p_cnt = 0;
uint16_t n_cnt = 0;

uint8_t val_tn[32];
uint8_t val_tp[32];
uint8_t val_bits = 0;

uint16_t tp = 0;
uint16_t tn = 0;

static uint32_t addr = 0;

void tm1_Isr() interrupt 1
{
	if (P07 || n_cnt > 100) {
		if (n_cnt) {
			tp = p_cnt;
			tn = n_cnt;
			p_cnt = 1;
			n_cnt = 0;
		} else {
			p_cnt += 1;
			n_cnt = 0;
		}
	} else {
		n_cnt += 1;
	}
}

void remote_init() {
	AUXR |= 0x80;			//?????1T??
	TMOD &= 0xF0;                                //??0
	TL0 = 0x30;				//???????
	TH0 = 0xF8;				//???????
	TF0 = 0;				//??TF1??
	TR0 = 1;				//???1????
	ET0 = 1;
	
	addr = param_get_remote_addr();
}


void* blink_interval = NULL;
void* exit_study_timeout = NULL;

void exit_study_callback(void* param) {
	exit_study_timeout = NULL;
	UNUSED(param);
}

void blink_callback(void* param) {
	XXD = !XXD;
	UNUSED(param);
}

static uint32_t val = 0;
static data uint8_t val_count = 0;
static data uint8_t studying = 0;

void remote_check() {
	uint8_t val_err = 1;
	uint16_t ts, ttp, ttn;
	
	ET0 = 0;
	ttp = tp;
	ttn = tn;
	
	tn = 0;
	tp = 0;
	ET0 = 1;
	if (ttp) {
		val_tn[val_bits] = ttn;
		val_tp[val_bits++] = ttp;
		val_bits = val_bits % sizeof(val_tn);
		ts = ttp + ttn;
		if (ts >= 0x18 && ts <= 0x22) {
			val = (val << 1) | (ttp > ttn);
			val_err = 0;
			val_count++;
		} else if (ttn > 100) {
			if (val_count >= 24) {
				// uart_send(&val, sizeof(val));
				if (remote_studying()) {
					addr = val & 0x00FFFFF0;
					param_set_remote_addr(addr);
					remote_study(0);
					remote_blink(0);
				} else if (exit_study_timeout) {
					task_refresh(exit_study_timeout);
				} else {
					if (val == (addr | 0x08)) {
						timed_relay_start();
					} else if (val == (addr | 0x04)) {
						timed_relay_stop(1);
					}
				}
				val_count = 0;
			}
		}
		
		if (val_err) {
			val = 0;
			val_count = 0;
		}
	}
}

void remote_study(uint8_t on) {
	if (exit_study_timeout || on == studying) {
		return;
	}
	studying = on;
	if (!on) {
		exit_study_timeout = task_add(1000, 0, exit_study_callback, NULL);
	}
}

uint8_t remote_studying() {
	return studying;
}

void remote_blink(uint8_t on) {
	if (!!on == !!blink_interval) {
		return;
	}
	if (on) {
		blink_interval = task_add(500, 500, blink_callback, NULL);
	} else {
		task_remove(blink_interval);
		blink_interval = NULL;
		XXD = 1;
	}
}