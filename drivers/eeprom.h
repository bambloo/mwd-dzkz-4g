#ifndef __EEPROM_H_
#define __EEPROM_H_

extern void eeprom_read(char *dst, unsigned int src, unsigned int number);
extern void eeprom_erase(unsigned int EE_address);
extern void eeprom_write(unsigned int dst, char *src, unsigned int number);

#endif
