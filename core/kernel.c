#include "kernel.h"
#include "task.h"

#include "gpio.h"
#include "gsm.h"
#include "uart.h"
#include "key.h"
#include "remote.h"
#include "mode.h"
#include "param.h"

 void mode_setup_init(int, int);
 void mode_setup_key(int, int);

 void mode_main_init(int, int);
 void mode_main_key(int, int);

 void mode_countdown_init(int, int);
 void mode_countdown_key(int, int);

void kernel_init() {
//	EA = 1;
	P_SW2 |= 0x80;
	
	task_init();
  gsm_init();
	
	mode_setup(MODE_SETUP, mode_setup_key, mode_setup_init, NULL);
	mode_setup(MODE_MAIN, mode_main_key, mode_main_init, NULL);
	mode_setup(MODE_COUNTDOWN, mode_countdown_key, mode_countdown_init, NULL);
	
	mode_switch(MODE_SETUP, 0);
//	
//	param_load();
//	remote_init();
}

void kernel_entry(void) {
  kernel_init();	
	
  while(1) {
    task_check();
		keys_check();
		uart_check(&global_uart);
//		
//		remote_check();
//		mode_tick();
  }
}