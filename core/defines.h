#ifndef _DEFINES_H_
#define _DEFINES_H_

#ifndef NULL
#define NULL 0
#endif

#ifndef MAIN_FOSC
#define MAIN_FOSC 40000000UL
#endif

#ifndef BAUD_RATE
#define BAUD_RATE 115200
#endif

typedef unsigned char uint8_t;
typedef unsigned int uint16_t;
typedef unsigned long uint32_t;

typedef char int8_t;
typedef int int16_t;
typedef long int32_t;

#define CALC_CRC(crc, byte) do { \
    int i; \
    unsigned ubyte = byte;\
    crc ^= ubyte;\
    for (i = 0; i < 8; i++) {\
      if (crc & 1) {\
        crc = (crc >> 1) ^ 0xA001;\
      } else {\
        crc = crc >> 1;\
      }\
    } \
} while(0)

#define UNUSED(a) do { a = a; } while(0)

#endif