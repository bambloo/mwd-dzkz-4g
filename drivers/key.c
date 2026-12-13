#include "task.h"
#include "key.h"
#include "gpio.h"
#include "defines.h"
#include "stc8h.h"
#include "ledseg.h"
#include "remote.h"

#define KEY_COUNT 64

typedef enum {
  UP,
  WAIT_DOWN,
  DOWN,
  LONG,
  WAIT_UP,
} key_state_t;

key_listener_t g_listener = NULL;

typedef struct {
  int port;
  int pin;
  int down_state;
  int val;
  
  key_state_t state;
  int count;
  
  void* timeout;
} key_desc_t;

key_desc_t keys[KEY_COUNT];
static int key_count = 0;
static int cap_key_state = 0;

static int cap_key_max[8] = {0, 0, 0, 0, 0, 0, 0, 0};
static int cap_key_cnt[8] = {0, 0, 0, 0, 0, 0, 0, 0};
static int cap_key_val[8] = {0, 0, 0, 0, 0, 0, 0, 0};

//void TKSU_Interrupt(void) interrupt 13
//{
//	static unsigned char	j, i;
//	j = TSSTA2;
//	i = TSSTA1;
//	if(j & 0x40)
//	{
//		TSSTA2 |= 0x40;
//	}
//	if(j & 0x80)
//	{
//		j &= 0x0f;
//		cap_key_val[j] = TSDAT;
//		if (cap_key_val[j] > cap_key_max[j]) {
//			if (++cap_key_cnt[j] >= 10) {
//				cap_key_max[j] += (cap_key_val[j] - cap_key_max[j]) / 5;
//			}
//		} else {
//			cap_key_cnt[j] = 0;
//		}
//		TSSTA2 |= 0x80;
//	}
//}

void add_key(int port, int pin, int down_state, int val) {
  keys[key_count].port = port;
  keys[key_count].pin = pin;
  keys[key_count].down_state = (!!down_state) * (1 << pin);
  keys[key_count].val = val;
  keys[key_count].state = UP;
  keys[key_count].timeout = 0;

  key_count += 1;
}

//int is_key_down_cap(key_desc_t *desc) {
//	return cap_key_max[desc->pin] - cap_key_val[desc->pin] > 2000;
////	return count > 20;
//}

int is_key_down_res(key_desc_t *desc) {
  return gpio_get_pin(desc->port, 1 << desc->pin) == desc->down_state;
}

#define is_key_down is_key_down_res

void check_key_interval(key_desc_t* desc) {
  switch(desc->state) {
    case WAIT_DOWN:
      if (is_key_down(desc)) {
        desc->state = DOWN;
        if (g_listener) {
          g_listener(desc->val, KEY_DOWN);
        }
        desc->count = 0;
      } else {
        desc->state = UP;
        task_remove(desc->timeout);
        desc->timeout = NULL;
      }
      break;
    case DOWN:
    case WAIT_UP:
      if (is_key_down(desc)) {
        desc->state = DOWN;
        desc->count += 1;
        if (g_listener && desc->count >= 30 && (((desc->count - 30) % 2) == 0) ) {
          g_listener(desc->val, KEY_LONG);
        }
      } else if (desc->state == WAIT_UP){
        desc->state = UP;
        if (g_listener) {
          g_listener(desc->val, KEY_UP);
        }
        task_remove(desc->timeout);
        desc->timeout = NULL;
      } else {
        desc->state = WAIT_UP;
      }
    default:
      break;
  }
}

void check_key(key_desc_t *desc) {
  if (!desc->timeout && desc->state == UP && is_key_down(desc)) {
    desc->timeout = task_add(50, 50, (task_routine_t)check_key_interval, desc);
    desc->state = WAIT_DOWN;
    desc->count = 0;
  }
}

void keys_check() {
	static int i;
  for(i = 0; i < key_count; i++) {
    check_key(&keys[i]);
  }
// ledseg_set_hex(cap_key_max[7]);
}

void register_key_listener(key_listener_t listener) {
	static int i;
  g_listener = listener;
	if (!listener) {
		for(i = 0; i < key_count; i++) {
			if (keys[i].timeout) {
				task_remove(keys[i].timeout);
			}
		}
		key_count = 0;
	}
}