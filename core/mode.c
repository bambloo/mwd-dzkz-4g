#include <stc8h.h>
#include "mode.h"
#include "defines.h"

void default_init(int enter, int param) {
	UNUSED(enter);
	UNUSED(param);
}

void default_key(int key, int event) {
	UNUSED(key);
	UNUSED(event);
}

mode_t modes[MWD_MODE_NR] = { { default_init, default_key } };
int mode = 0;

void mode_setup(int mode_index, key_listener_t key_listener, mode_init_t init, mode_tick_t tick) {
	modes[mode_index].key_listener = key_listener;
	modes[mode_index].init = init;
	modes[mode_index].tick = tick;
}

void mode_switch(int mode_index, int param) {
	modes[mode].init(0, param);
  register_key_listener(0);
	
	mode = mode_index;
	modes[mode_index].init(1, param);
	register_key_listener(modes[mode].key_listener);
}

//void mode_tick() {
//	if (modes[mode].tick) {
//		modes[mode].tick();
//	}
//}
