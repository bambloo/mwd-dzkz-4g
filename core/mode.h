#ifndef _MODE_H_
#define _MODE_H_

#include "key.h"
#include "stc8h.h"

#define PIN_LED_RUN		P04
#define PIN_LED_STP		P52

#define PIN_CON_TEC		P51
#define PIN_CON_LED		P36

#define PIN_KEY_SET		P17
#define PIN_KEY_UP		P16
#define PIN_KEY_DOWN	P11
#define PIN_KEY_LED		P10

enum mwd_modes{
	MODE_NONE,
	MODE_SETUP,
	MODE_MAIN,
	MODE_COUNTDOWN,
	MWD_MODE_NR
};

enum keyval {
	KEYVAL_KEY1 = 1,
	KEYVAL_KEY2 = 2,
	KEYVAL_KEY3 = 3,
	KEYVAL_KEY4 = 4,
};

typedef void (*mode_init_t)(int enter, int param);
typedef void (*mode_tick_t)(void);

typedef struct mode {
	key_listener_t key_listener;
	mode_init_t init;
	mode_tick_t tick;
} mode_t;

typedef struct {
	int delta;
} humi_param_t;

typedef struct {
	int humi;
} user_param_t;

typedef struct {
	int				 invalid;
	humi_param_t humi;
	user_param_t user;
} param_t;

extern param_t global_param;
extern char global_state;

void mode_setup(int mode_index, key_listener_t key_listener, mode_init_t init, mode_tick_t tick);
void mode_switch(int mode_index, int param);
void mode_tick();

void mode_save_param();

#endif