#include "list.h"
#include "task.h"
#include "intrins.h"
#include "stc8h.h"
#include "defines.h"
#include "kernel.h"

#define TIMEOUT_ITEM_NUM  16
#define TIMER0_RELOAD (65536UL - (MAIN_FOSC / KERNEL_TICK_HZ))

typedef enum timeout_type {
  CLEAR,
  TIMEOUT,
  INTERVAL,
} task_type_t;

volatile int timeout_count = 0;

typedef struct task {
  blist_node_t norm_node;
  task_type_t type;
  void*   userdata;
  short   delay;
  short   count;
  short   slice;
  
  task_routine_t routine;
} task_t;

xdata task_t timeout_items[TIMEOUT_ITEM_NUM];
blist_t timeout_empty_list;
blist_t timeout_count_list;

void timer1_int (void) interrupt 3
{
 	timeout_count += 1;
  TF1 = 0;                 // clear timer
}

void task_init(void) {
	int i;
  blist_init(&timeout_empty_list);
  blist_init(&timeout_count_list);
  
  for (i = 0; i < TIMEOUT_ITEM_NUM; i++) {
    blist_insert_tail(&timeout_empty_list, &timeout_items[i].norm_node);
  }
	
	AUXR &= 0xBF;                   // 12T mode
	TMOD &= 0x0F;                   // timer, auto-reload
	TL1 = 0xFB;                     // 
	TH1 = 0xF2;                     //
	TF1 = 0;                        // clear it
	ET1 = 1;                        // enable it
	TR1 = 1;                        // start
}

task_handle_t task_add(short delay, short slice, task_routine_t routine,
                       void* user_data) {
  //HAL_NVIC_DisableIRQ(TIM2_IRQn);
  void* res = NULL;
  if (timeout_empty_list.head.next != &timeout_empty_list.head) {
    task_t *timeout = (task_t*)timeout_empty_list.head.next;
    timeout->type = (slice == 0) ? TIMEOUT : INTERVAL;
    timeout->delay = delay;
    timeout->count = delay;
    timeout->slice = slice;
    timeout->userdata = user_data;
    timeout->routine = routine;
    
    blist_remove(&timeout->norm_node);
    blist_insert_tail(&timeout_count_list, &timeout->norm_node);
    
    res = timeout;
  } else {
    while(1);
  }
  //HAL_NVIC_EnableIRQ(TIM2_IRQn);
  return res;
}

void task_refresh(task_handle_t handle) {
  task_t *t = (task_t*) handle;
	if (t) {
		t->count = (t->type == TIMEOUT) ? t->delay : t->slice;
	}
}

void task_remove(task_handle_t handle) {
  task_t *t = (task_t*) handle;
	if (!handle) {
		return;
	}
  t->type = CLEAR;
}

void task_check(void)
{
	static blist_node_t *node, *next;
  static task_t *timeout;
  if (timeout_count == 0) {
    return;
  }
  //HAL_NVIC_DisableIRQ(TIM2_IRQn);
  
  for (node = timeout_count_list.head.next; node != &timeout_count_list.head; node = node->next) {
    timeout = (task_t*)node;
    if (timeout->type == CLEAR) {
      continue;
    }
    timeout->count -= timeout_count;
    if (timeout->count <= 0) {
      if (timeout->type == TIMEOUT) {
        timeout->type = CLEAR;
      } else {
        timeout->count += timeout->slice;
      }
      timeout->routine(timeout->userdata);
    }
  }
  
  for(node = timeout_count_list.head.next; node != &timeout_count_list.head;) {
    next = node->next;
    timeout = (task_t*)node;
    if (timeout->type == CLEAR) {
      blist_remove(node);
      blist_insert_tail(&timeout_empty_list, node);
    }
    node = next;
  }
  timeout_count = 0;
  //HAL_NVIC_EnableIRQ(TIM2_IRQn);
}
