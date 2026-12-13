#ifndef _KEY_H_
#define _KEY_H_

enum KeyEvent {
  KEY_UP = 1,
  KEY_DOWN = 2,
  KEY_LONG = 3,
};

typedef void (*key_listener_t)(int keyval, int event);
void add_key(int port, int pin, int down_state, int val);
void keys_check();
void register_key_listener(key_listener_t listener);
#endif