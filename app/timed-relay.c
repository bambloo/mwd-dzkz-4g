#include "stc8h.h"
#include "timed-relay.h"
#include "relay.h"
#include "task.h"
#include "ledseg.h"
#include "gpio.h"
#include "detect.h"
#include "param.h"

static int counter = 0;
static int counter_10sec = 0;
static void *counting_timer_interval = NULL;

static void *operation_timeout = NULL;

//void operation_callback(void *param) {
//	operation_timeout = NULL;
//	UNUSED(param);
//}

void timed_relay_stop(uint8_t clear) {
//	if (operation_timeout) {
//    refresh_timeout(operation_timeout);
//    return;
//  }
//  operation_timeout = set_timeout(1000, operation_callback, NULL);
//	
	if (clear) {
		if (!AQXD || global_error) {
			AQXD = 1;
			global_error = 0;
			return;
		}
  }
	if (counting_timer_interval) {
		task_remove(counting_timer_interval);
		counting_timer_interval = NULL;
	}
	counter_10sec = 0;
	counter = 0;
	relay_open();
	
	DJSD = 1;
}

void counting_timer(void* userdata) {
	DJSD = !DJSD;
	if (++counter_10sec < 60) {
		return;
	}
	counter_10sec = 0;
	if (--counter == 0) {
		timed_relay_stop(1);
	}
	ledseg_set_dec(counter, 0);
	UNUSED(userdata);
}

void timed_relay_start() {
//	if (operation_timeout) {
//    refresh_timeout(operation_timeout);
//    return;
//  }
//  operation_timeout = set_timeout(1000, operation_callback, NULL);
//
	if (relay_closed()) {
		return;
	}
	if (!AQXD) {
		AQXD = 1;
		return;
	}
	if (counter != 0) {
		counting_timer_interval = task_add(1000, 1000, counting_timer, 0);
	}
	relay_close();
}

void timed_relay_start_remote(uint16_t minutes) {
	if (minutes > 999) {
		return;
	}
	if ((!AQXD || global_error) && !minutes) {
		global_error = 0;
		AQXD = 1;
		return;
	}
	if (counting_timer_interval) {
		task_remove(counting_timer_interval);
		counting_timer_interval = NULL;
	}
	counter = minutes;
	counter_10sec = 0;
	if (relay_closed()) {
		if (counter) {
			counting_timer_interval = task_add(1000, 1000, counting_timer, NULL);
		}
	} else {
		timed_relay_start();
	}
	if (counter) {
		ledseg_set_dec(counter, 0);
	}
}

void timed_relay_add_time(int value) {
	if (relay_closed()) {
		return;
	}
	counter += value;
	if (counter > 999) {
		counter -= 1000;
	}
	ledseg_set_dec(counter, 0);
}

void timed_relay_sub_time(int value) {
	if (relay_closed()) {
		return;
	}
	counter -= value;
	if (counter < 0) {
		counter += 1000;
	}
	ledseg_set_dec(counter, 0);
}

uint8_t timed_relay_rem_time() {
	return counter || counter_10sec;
}

uint16_t timed_relay_remaining_seconds(void) {
	return (uint16_t)counter * 60U - (uint16_t)counter_10sec;
}