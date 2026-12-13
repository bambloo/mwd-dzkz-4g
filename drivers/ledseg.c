#include "ledseg.h"
#include "stc8h.h"

unsigned int NUMBER_PATTERN[16] = {
	LEDSEG_PATTERN_0,
	LEDSEG_PATTERN_1,
	LEDSEG_PATTERN_2,
	LEDSEG_PATTERN_3,
	LEDSEG_PATTERN_4,
	LEDSEG_PATTERN_5,
	LEDSEG_PATTERN_6,
	LEDSEG_PATTERN_7,
	LEDSEG_PATTERN_8,
	LEDSEG_PATTERN_9,
	LEDSEG_PATTERN_A,
	LEDSEG_PATTERN_B,
	LEDSEG_PATTERN_C,
	LEDSEG_PATTERN_D,
	LEDSEG_PATTERN_E,
	LEDSEG_PATTERN_F,
};

#define CONCAT(a, b) (a ## b)
#define SET_COM_DC(com, val) do { CONCAT(com, _DC_L) = ((val) & 0xff); CONCAT(com, _DC_H) = ((val) >> 8); } while(0)

void ledseg_all_on() {
	SET_COM_DC(COM0, LEDSEG_PATTERN_ALL_ON);
	SET_COM_DC(COM1, LEDSEG_PATTERN_ALL_ON);
	// SET_COM_DC(COM2, 0x037e);
	SET_COM_DC(COM2, LEDSEG_PATTERN_ALL_ON);
	SET_COM_DC(COM3, LEDSEG_PATTERN_ALL_ON);
	// SET_COM_DC(COM5, 0x037e);
	
	LEDCTRL |= 0x80;
}

void ledseg_all_off() {
	SET_COM_DC(COM0, 0x0000);
	SET_COM_DC(COM1, 0x0000);
	// SET_COM_DC(COM2, 0x0000);
	SET_COM_DC(COM3, 0x0000);
	SET_COM_DC(COM4, 0x0000);
	// SET_COM_DC(COM5, 0x0000);
	LEDCTRL &= 0x7F;
}

//void ledseg_set_hex(unsigned int val) {
//	SET_COM_DC(COM0, NUMBER_PATTERN[val & 0xf]);
//	val >>= 4;
//	SET_COM_DC(COM1, NUMBER_PATTERN[val & 0xf]);
//	val >>= 4;
//	SET_COM_DC(COM2, NUMBER_PATTERN[val & 0xf]);
//	val >>= 4;
//	SET_COM_DC(COM3, NUMBER_PATTERN[val & 0xf]);
//	LEDCTRL |= 0x80;
//}

void ledseg_set_dec(unsigned int val, uint8_t dot) {
	SET_COM_DC(COM0, NUMBER_PATTERN[val % 10] | (LEDSEG_DP * ((dot & 0x1) != 0)));
	val /= 10;
	SET_COM_DC(COM1, NUMBER_PATTERN[val % 10] | (LEDSEG_DP * ((dot & 0x2) != 0)));
	val /= 10;
	SET_COM_DC(COM2, NUMBER_PATTERN[val % 10] | (LEDSEG_DP * ((dot & 0x4) != 0)));
	val /= 10;
	SET_COM_DC(COM3, NUMBER_PATTERN[val % 10] | (LEDSEG_DP * ((dot & 0x8) != 0)));
	LEDCTRL |= 0x80;
}

void ledseg_set_vol(unsigned int val, uint8_t dot) {
	SET_COM_DC(COM0, LEDSEG_PATTERN_U);
	SET_COM_DC(COM1, NUMBER_PATTERN[val % 10] | (LEDSEG_DP * ((dot & 0x2) != 0)));
	val /= 10;
	SET_COM_DC(COM2, NUMBER_PATTERN[val % 10] | (LEDSEG_DP * ((dot & 0x4) != 0)));
	val /= 10;
	SET_COM_DC(COM3, NUMBER_PATTERN[val % 10] | (LEDSEG_DP * ((dot & 0x8) != 0)));
	LEDCTRL |= 0x80;
}

void ledseg_set_cur(unsigned int val, uint8_t dot) {
	SET_COM_DC(COM0, LEDSEG_PATTERN_A);
	SET_COM_DC(COM1, NUMBER_PATTERN[val % 10] | (LEDSEG_DP * ((dot & 0x2) != 0)));
	val /= 10;
	SET_COM_DC(COM2, NUMBER_PATTERN[val % 10] | (LEDSEG_DP * ((dot & 0x4) != 0)));
	val /= 10;
	SET_COM_DC(COM3, NUMBER_PATTERN[val % 10] | (LEDSEG_DP * ((dot & 0x8) != 0)));
	LEDCTRL |= 0x80;
}

void ledseg_set_err(unsigned char val) {
	SET_COM_DC(COM0, NUMBER_PATTERN[val]);
	val /= 10;
	SET_COM_DC(COM1, NUMBER_PATTERN[val]);
	SET_COM_DC(COM2, 0);
	SET_COM_DC(COM3, LEDSEG_PATTERN_E);
}