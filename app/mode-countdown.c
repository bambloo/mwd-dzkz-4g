//#include "mode.h"
//#include "defines.h"
//#include "ledseg.h"
//#include "mode-countdown.h"

//static int16_t countdown_value = 0;
//static uint8_t repeat_step = 1;

//uint16_t mode_countdown_get() {
//	return countdown_value;
//}

//void mode_countdown_set(uint16_t value) {
//	if (value > 999) {
//		value = 999;
//	}
//	countdown_value = value;
//}

//static void countdown_adjust(int key, uint8_t step) {
//	if (key == KEYVAL_KEY1) {
//		countdown_value += step;
//		if (countdown_value > 999) {
//			countdown_value -= 1000;
//		}
//	} else if (key == KEYVAL_KEY2) {
//		countdown_value -= step;
//		if (countdown_value < 0) {
//			countdown_value += 1000;
//		}
//	}
//	mode_countdown_set(countdown_value);
//	ledseg_set_dec(mode_countdown_get(), 0);
//}

//void mode_countdown_init(int enter, int param) {
//	if (!enter) {
//		return;
//	}
//	repeat_step = 1;
//	countdown_value = 0;
//	add_key(0, 1, 0, KEYVAL_KEY1);
//	add_key(5, 2, 0, KEYVAL_KEY2);
//	add_key(4, 7, 0, KEYVAL_KEY3);
//	ledseg_set_dec(mode_countdown_get(), 0);
//	
//	UNUSED(param);
//}

//void mode_countdown_key(int key, int event) {
//	if (key == KEYVAL_KEY3 && event == KEY_UP) {
//		mode_switch(MODE_MAIN, 0);
//		return;
//	}

//	if (key != KEYVAL_KEY1 && key != KEYVAL_KEY2) {
//		return;
//	}

//	if (event == KEY_DOWN) {
//		repeat_step = 2;
//		countdown_adjust(key, 1);
//	} else if (event == KEY_LONG) {
//		countdown_adjust(key, repeat_step);
//		if (repeat_step < 20) {
//			repeat_step += 1;
//		}
//	} else if (event == KEY_UP) {
//		repeat_step = 1;
//	}
//}
