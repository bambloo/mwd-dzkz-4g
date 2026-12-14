#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "param.h"

static unsigned char eeprom[512];
static unsigned int erases;
static unsigned int writes;

void eeprom_read(char *dst, unsigned int src, unsigned int number) {
	assert(src + number <= sizeof(eeprom));
	memcpy(dst, eeprom + src, number);
}

void eeprom_erase(unsigned int address) {
	assert(address == 0);
	memset(eeprom, 0xFF, sizeof(eeprom));
	erases++;
}

void eeprom_write(unsigned int dst, char *src, unsigned int number) {
	unsigned int i;
	assert(dst + number <= sizeof(eeprom));
	for (i = 0; i < number; i++) {
		assert(eeprom[dst + i] == 0xFF);
		eeprom[dst + i] = (unsigned char)src[i];
	}
	writes++;
}

int main(void) {
	const char first_id[] = "01234567";
	const char second_id[] = "87654321";
	uint32_t address = 0x00123450UL;

	memset(eeprom, 0xFF, sizeof(eeprom));
	param_load();
	assert((uint8_t)param_get_gsm_id()[0] == 0xFF);
	param_set_remote_addr(address);
	param_set_gsm_id(first_id);
	assert(erases == 2 && writes == 2);
	param_load();
	assert(param_get_remote_addr() == address);
	assert(strcmp(param_get_gsm_id(), first_id) == 0);

	param_set_gsm_id(second_id);
	param_load();
	assert(param_get_remote_addr() == address);
	assert(strcmp(param_get_gsm_id(), second_id) == 0);
	param_set_remote_addr(0x000abc00UL);
	param_load();
	assert(param_get_remote_addr() == 0x000abc00UL);
	assert(strcmp(param_get_gsm_id(), second_id) == 0);

	memset(eeprom, 0xFF, sizeof(eeprom));
	memcpy(eeprom + sizeof(address) + 1, "1234567890abcdef", 17);
	param_load();
	assert((uint8_t)param_get_gsm_id()[0] == 0xFF);

	memset(eeprom, 0xFF, sizeof(eeprom));
	memcpy(eeprom, &address, sizeof(address));
	eeprom[sizeof(address)] = 1;
	param_load();
	assert(param_get_remote_addr() == address);
	assert((uint8_t)param_get_gsm_id()[0] == 0xFF);
	param_set_gsm_id(second_id);
	param_load();
	assert(param_get_remote_addr() == address);
	assert(strcmp(param_get_gsm_id(), second_id) == 0);

	puts("Parameter persistence tests passed");
	return 0;
}
