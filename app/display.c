#include "display.h"
#include "detect.h"
#include "gsm.h"
#include "ledseg.h"
#include "param.h"
#include "task.h"
#include "timed-relay.h"

static void *display_interval = NULL;
static uint8_t current_dis_val = 0;
static uint16_t curr = 0;
static uint16_t volt = 0;

void display_refresh() {
  if (timed_relay_rem_time()) {
    return;
  }
  if (global_error) {
    ledseg_set_err(global_error - 1);
    gsm_send_status(0, curr, volt, 0);
  } else {
    if (current_dis_val < 1) {
      curr = detect_get_value(current_dis_val);
      ledseg_set_cur(curr, 0);
    } else {
      volt = detect_get_value(current_dis_val);
      ledseg_set_vol(volt, 0);
    }
    current_dis_val += 1;
    if (current_dis_val >= 2) {
      current_dis_val = 0;
    }
  }
}

static void displayer(void *param) {
  display_refresh();
  UNUSED(param);
}

void display_enable(uint8_t enabled) {
  if (enabled) {
    if (display_interval) {
      display_refresh();
      return;
    }
    current_dis_val = 0;
    display_refresh();
    display_interval = task_add(2000, 2000, displayer, NULL);
  } else {
    task_remove(display_interval);
    display_interval = NULL;
  }
}