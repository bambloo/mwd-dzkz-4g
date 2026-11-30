#include "uart.h"
#include "string.h"
#include "stc8h.h"

static bit sending = 0;

bambloo_uart_t global_uart;

void dma_isr() interrupt 13 {
  if (DMA_UR1R_STA & 0x01) {
    DMA_UR1R_CR = 0xA0;
    DMA_UR1R_STA &= 0xFE;
  }
  if (DMA_UR1T_STA & 0x01) {
    DMA_UR1T_STA &= 0xFE;
    sending = 0;
  }
}


void debug_uart(bambloo_uart_t * uart) {
  __UNUSED(uart);
}

void uart_init(bambloo_uart_t *uart) {
  uart->last_dma = 0;
  
  uart->send_buf[0] = 0x3c;
  uart->send_buf[1] = 0xc3;
  
  P3M0 &= 0x3F;
  P3M1 &= 0x3F;
  
  ES = 0;         //初始化前关闭UART1中断
  TR1 = 0;
  AUXR &= ~0x01;     // S1 BRT Use Timer1;
  AUXR |= (1 << 6);  // Timer1 set as 1T mode
  TMOD &= ~(1 << 6); // Timer1 set As Timer
  TMOD &= ~0x30;     // Timer1_16bitAutoReload;
  TH1 = (uint8_t)((65536UL - (MAIN_FOSC / 4) / BAUD_RATE) / 256);
  TL1 = (uint8_t)((65536UL - (MAIN_FOSC / 4) / BAUD_RATE) % 256);
  ET1 = 0;
  INTCLKO &= ~0x02;
  TR1 = 1;

  SCON = (SCON & 0x3f) | 0x40;
  PS  = 1;
  // ES = 1;
  REN = 1;
  P_SW1 &= 0x3f;
  P_SW1 |= 0x40; // UART1 switch to, 0x00: P3.0 P3.1, 0x40: P3.6 P3.7, 0x80: P1.6 P1.7, 0xC0: P4.3 P4.4
  

  
  DMA_UR1R_CFG = 0x80;
  DMA_UR1R_STA = 0x00;
  DMA_UR1R_AMT = 31;
  DMA_UR1R_RXAH = ((uint16_t)uart->recv_dma) >> 8;
  DMA_UR1R_RXAL = ((uint16_t)uart->recv_dma);
  
  DMA_UR1R_CR = 0xA1;
}

void uart_set_callback(bambloo_uart_t *uart, byte_callback_t callback) {
  uart->callback = callback;
}
  

void check_uart(bambloo_uart_t *uart) {
  uint8_t dma_done, pos;
  DMA_UR1R_CFG &= 0x7F;
  dma_done = DMA_UR1R_DONE;
  DMA_UR1R_CFG |= 0x80;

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
  
  DMA_UR1T_CFG = 0x80;            // enable uart1 dma
  DMA_UR1T_STA = 0x00;            // clear status
  DMA_UR1T_AMT = len - 1;             // clear send count
  DMA_UR1T_TXAH = ((uint16_t)uart->send_buf) >> 8;
  DMA_UR1T_TXAL = ((uint16_t)uart->send_buf);
  DMA_UR1T_CR = 0xC0;             // start send
  return 0;
}