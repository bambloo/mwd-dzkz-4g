#ifndef _BAMBLOO_UART_H_
#define _BAMBLOO_UART_H_

#include "defines.h"

typedef void (*byte_callback_t)(uint8_t byte);
typedef struct {
  uint8_t  recv_dma[32];
  uint8_t  send_buf[128];
  
  uint8_t  last_dma;  
  byte_callback_t callback;
} bambloo_uart_t;

void uart_init(bambloo_uart_t *uart);
void uart_set_callback(bambloo_uart_t *uart, byte_callback_t);
uint8_t uart_send(bambloo_uart_t* uart, uint8_t* buf, uint8_t len);

void uart_check(bambloo_uart_t *uart);
void uart_debug(bambloo_uart_t *uart);

extern bambloo_uart_t global_uart;
#endif