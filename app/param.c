#include "param.h"
#include "eeprom.h"
#include <string.h>

#define PARAM_GSM_ID_VERSION 0xA7

typedef struct {
	uint32_t addr;
	uint8_t curr;
	char gsm_id[PARAM_GSM_ID_LENGTH + 1];
	uint8_t gsm_id_version;
} param_t;

static param_t global_param;

uint8_t global_error = 0;

static void param_save() {
	eeprom_erase(0);
	eeprom_write(0, (char*)&global_param, sizeof(global_param));
}

void param_load() {
	uint8_t i;
	eeprom_read((char*)&global_param, 0, sizeof(global_param));
	if (global_param.gsm_id_version != PARAM_GSM_ID_VERSION) {
		global_param.gsm_id[0] = (char)-1;
	} else {
		for (i = 0; i < PARAM_GSM_ID_LENGTH; i++) {
			if (global_param.gsm_id[i] < '0' || global_param.gsm_id[i] > '9') {
				global_param.gsm_id[0] = (char)-1;
				break;
			}
		}
	}
	global_param.gsm_id[PARAM_GSM_ID_LENGTH] = 0;
	global_param.gsm_id_version = PARAM_GSM_ID_VERSION;
	global_param.curr = 1;
}

void param_set_remote_addr(uint32_t addr) {
	global_param.addr = addr;
	param_save();
}

void param_set_gsm_id(const char *id) {
	memcpy(global_param.gsm_id, id, PARAM_GSM_ID_LENGTH);
	global_param.gsm_id[PARAM_GSM_ID_LENGTH] = 0;
	param_save();
}

//void param_set_curr(uint8_t b) {
//	global_param.curr = b;
//	eeprom_erase(0);
//	eeprom_write(0, (char*)&global_param, sizeof(global_param));
//}

uint32_t param_get_remote_addr() {
	return global_param.addr;
}

const char *param_get_gsm_id() {
	return global_param.gsm_id;
}

//uint8_t param_get_curr() {
//	if (global_param.curr & 0xFE) {
//		return 1;
//	}
//	return global_param.curr;
//}
