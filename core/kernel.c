#include "kernel.h"
#include "task.h"

#include "gpio.h"
#include "gsm.h"

static volatile unsigned long kernel_3s_runs;

static void kernel_task_3s(void *user_data)
{
  UNUSED(user_data);
  GZD = !GZD;
}

void kernel_init() {
	gpio_init();
  task_init();
  gsm_init();
  task_add(1000, 1000, kernel_task_3s, 0);
}

void kernel_entry(void) {
  kernel_init();
  while(1) {
    task_check();
  }
}