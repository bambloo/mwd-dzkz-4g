#include "param.h"
#include "eeprom.h"

typedef struct {
	uint32_t addr;
	uint8_t curr;
} param_t;

static param_t global_param;

uint8_t global_error = 0;

void param_load() {
	eeprom_read((char*)&global_param, 0, sizeof(global_param));
	global_param.curr = 1;
}

void param_set_remote_addr(uint32_t addr) {
	global_param.addr = addr;
	eeprom_erase(0);
	eeprom_write(0, (char*)&global_param, sizeof(global_param));
}

//void param_set_curr(uint8_t b) {
//	global_param.curr = b;
//	eeprom_erase(0);
//	eeprom_write(0, (char*)&global_param, sizeof(global_param));
//}

uint32_t param_get_remote_addr() {
	return global_param.addr;
}

//uint8_t param_get_curr() {
//	if (global_param.curr & 0xFE) {
//		return 1;
//	}
//	return global_param.curr;
//}
