#include "uart.h"
#include "string.h"
#include "stc8h.h"

static bit sending = 0;

bambloo_uart_t global_uart;

void dma_isr() interrupt 13 {
  if (DMA_UR2R_STA & 0x01) {
    DMA_UR2R_CR = 0xA0;
    DMA_UR2R_STA &= 0xFE;
  }
  if (DMA_UR2T_STA & 0x01) {
    DMA_UR2T_STA &= 0xFE;
    sending = 0;
  }
}


void uart_debug(bambloo_uart_t * uart) {
  UNUSED(uart);
}

void uart_init(bambloo_uart_t *uart) {
  uart->last_dma = 0;
  
  uart->send_buf[0] = 0x3c;
  uart->send_buf[1] = 0xc3;
  
  P1M0 &= 0xFC;
  P1M1 &= 0xFC;
  
	IE2 &= 0xFE;	// turn off UART2 interrupt
	
	S2CON = 0x50;
	AUXR |= 0x04;
  T2H = (uint8_t)((65536UL - (MAIN_FOSC / 4) / BAUD_RATE) / 256);
  T2L = (uint8_t)((65536UL - (MAIN_FOSC / 4) / BAUD_RATE) % 256);
	AUXR |= 0x10;

  DMA_UR2R_CFG = 0x80;
  DMA_UR2R_STA = 0x00;
  DMA_UR2R_AMT = 31;
  DMA_UR2R_RXAH = ((uint16_t)uart->recv_dma) >> 8;
  DMA_UR2R_RXAL = ((uint16_t)uart->recv_dma);
  
  DMA_UR2R_CR = 0xA1;
}

void uart_set_callback(bambloo_uart_t *uart, byte_callback_t callback) {
  uart->callback = callback;
}
  

void uart_check(bambloo_uart_t *uart) {
  uint8_t dma_done, pos;
  DMA_UR2R_CFG &= 0x7F;
  dma_done = DMA_UR2R_DONE;
  DMA_UR2R_CFG |= 0x80;

  pos = uart->last_dma;
  if(dma_done != pos) {
    uint8_t byte = uart->recv_dma[pos];
    uart->last_dma = (pos + 1) & (sizeof(uart->recv_dma) - 1);
    
    if (uart->callback) {
      uart->callback(byte);
    }
  }
}

uint8_t uart_send(bambloo_uart_t *uart, uint8_t* buf, uint8_t len) {
  if (sending) {
    return 0x01;
  }
  
  sending = 1;
  
  memcpy(uart->send_buf, buf, len);
  
  DMA_UR2T_CFG = 0x80;            // enable uart1 dma
  DMA_UR2T_STA = 0x00;            // clear status
  DMA_UR2T_AMT = len - 1;             // clear send count
  DMA_UR2T_TXAH = ((uint16_t)uart->send_buf) >> 8;
  DMA_UR2T_TXAL = ((uint16_t)uart->send_buf);
  DMA_UR2T_CR = 0xC0;             // start send
  return 0;
}