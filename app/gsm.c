#include "gsm.h"

#include "defines.h"
#include "gpio.h"
#include "task.h"
#include "uart.h"

static task_handle_t gsm_start_task;

static void byte_callback(uint8_t byte) {
}

static void gsm_start_task_callback(void *user_data)
{
 	uart_send(&global_uart, "AT\r\n", 4);
//  static uint8_t phase;
//  static uint8_t ticks;
//  UNUSED(user_data);

//  ticks++;
//  if (phase == 0 && ticks >= 5) {
//    GSM_VDD_EN = 1;
//    phase = 1;
//    ticks = 0;
//  } else if (phase == 1 && ticks >= 5) {
//    G_EN = 0;
//    phase = 2;
//    ticks = 0;
//  } else if (phase == 2 && ticks >= 10) {
//    G_EN = 1;
//    task_remove(gsm_start_task);
//  }
}

void gsm_init(void)
{
	uart_init(&global_uart);
	uart_set_callback(&global_uart, byte_callback);
  gsm_start_task = task_add(1000, 1000, gsm_start_task_callback, 0);
}