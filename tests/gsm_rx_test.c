#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "../app/gsm.c"

bambloo_uart_t global_uart;
uint8_t global_error;
static unsigned int stop_count;
static unsigned int start_count;
static uint16_t last_minutes;
static unsigned int id_writes;

void uart_init(bambloo_uart_t *uart) { UNUSED(uart); }
void uart_set_callback(bambloo_uart_t *uart, byte_callback_t callback) { UNUSED(uart); UNUSED(callback); }
uint8_t uart_send(bambloo_uart_t *uart, uint8_t *buf, uint8_t len) { UNUSED(uart); UNUSED(buf); UNUSED(len); return 0; }
task_handle_t task_add(short delay, short slice, task_routine_t routine, void *user_data) {
  UNUSED(delay); UNUSED(slice); UNUSED(routine); UNUSED(user_data);
  return &stop_count;
}
void task_remove(task_handle_t handle) { UNUSED(handle); }
void task_refresh(task_handle_t handle) { UNUSED(handle); }
static char saved_id[PARAM_GSM_ID_LENGTH + 1];
void param_set_gsm_id(const char *id) {
  memcpy(saved_id, id, PARAM_GSM_ID_LENGTH);
  saved_id[PARAM_GSM_ID_LENGTH] = 0;
  id_writes++;
}
const char *param_get_gsm_id(void) { return saved_id; }
uint8_t relay_closed(void) { return 0; }
int32_t detect_get_variance(uint8_t channel) { UNUSED(channel); return 0; }
uint16_t timed_relay_remaining_seconds(void) { return 0; }
void timed_relay_stop(uint8_t clear) { assert(clear == 0); stop_count++; }
void timed_relay_start_remote(uint16_t minutes) { start_count++; last_minutes = minutes; }

static void feed(const char *data) {
  on_data(data);
}

int main(int argc, char **argv) {
  if (argc == 2 && strcmp(argv[1], "--id") == 0) {
    feed("i,0123");
    assert(id_writes == 0);
    feed("4567#");
    assert(id_writes == 1 && strcmp(param_get_gsm_id(), "01234567") == 0);
    assert(at_send_buff[2].len == 11);
    assert(memcmp(at_send_buff[2].buff, "i,01234567#", 11) == 0);
    feed("i,short#i,012345678#i,0123456a#");
    assert(id_writes == 1);
    strcpy(at_pair.key, "MIPOPEN");
    strcpy(at_pair.value, "\"0,0");
    on_at_pair();
    assert(at_send_buff[4].len == 11);
    assert(memcmp(at_send_buff[4].buff, "i,01234567#", 11) == 0);
    saved_id[0] = (char)-1;
    on_at_pair();
    assert(at_send_buff[6].len == 10);
    assert(memcmp(at_send_buff[6].buff, "i,unknown#", 10) == 0);
    puts("GSM ID receive tests passed");
    return 0;
  }

  gsm_status_interval = &stop_count;
  feed("d,");
  feed("1,9");
  assert(start_count == 0);
  feed("99#");
  assert(start_count == 1 && last_minutes == 999);
  feed("d,0#d,1,0#");
  assert(start_count == 2 && last_minutes == 0 && stop_count == 1);

  feed("d,2,5#");
  assert(start_count == 2 && stop_count == 1);
  feed("d,1,1000#");
  assert(start_count == 2 && stop_count == 1);
  feed("d,1,1x#");
  assert(start_count == 2 && stop_count == 1);
  feed("d,10#");
  assert(start_count == 2 && stop_count == 1);
  feed("d,1,#");
  assert(start_count == 2 && stop_count == 1);
  feed("d,1,005#");
  assert(start_count == 3 && last_minutes == 5);
  if (argc == 2 && strcmp(argv[1], "--detect") == 0) {
    puts("GSM detect command tests passed");
    return 0;
  }

  feed("i,0123");
  feed("4567#");
  assert(id_writes == 1 && memcmp(param_get_gsm_id(), "01234567", 9) == 0);
  feed("i,0123456a#i,012345678#");
  assert(id_writes == 1);
  feed("01234567890123456789d,1#d,1#");
  assert(start_count == 4);

  feed("d,1,5");
  stop_heartbeat();
  feed("#");
  assert(start_count == 4);
  gsm_status_interval = NULL;
  feed("d,1#d,1,5#d,0#");
  assert(start_count == 4 && stop_count == 2);
  puts("GSM receive tests passed");
  return 0;
}