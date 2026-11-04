#include "gsm.h"

#include "defines.h"
#include "gpio.h"
#include "task.h"

static task_handle_t gsm_start_task;

static void gsm_start_task_callback(void *user_data)
{
  static unsigned char phase;
  static unsigned char ticks;
  UNUSED(user_data);

  ticks++;
  if (phase == 0 && ticks >= 5) {
    GSM_VDD_EN = 1;
    phase = 1;
    ticks = 0;
  } else if (phase == 1 && ticks >= 5) {
    G_EN = 0;
    phase = 2;
    ticks = 0;
  } else if (phase == 2 && ticks >= 10) {
    G_EN = 1;
    task_remove(gsm_start_task);
  }
}

void gsm_init(void)
{
  gsm_start_task = task_add(100, 100, gsm_start_task_callback, 0);
}