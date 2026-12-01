#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "gsm.h"
#include "task.h"
#include "uart.h"

bambloo_uart_t global_uart;
static byte_callback_t receive_byte;
static task_routine_t periodic_task;
static task_routine_t timeout_task;
static int uart_busy;
static uint8_t sent[128];
static uint8_t sent_length;
static unsigned int callback_count;
static gsm_at_result_t result;
static uint8_t overflow;
static uint8_t pair_count;
static char keys[GSM_AT_MAX_PAIRS][GSM_AT_KEY_SIZE];
static char values[GSM_AT_MAX_PAIRS][GSM_AT_VALUE_SIZE];
static void *result_user_data;
static gsm_at_map_t saved_map;

void uart_init(bambloo_uart_t *uart) { UNUSED(uart); }
void uart_set_callback(bambloo_uart_t *uart, byte_callback_t callback)
{
  UNUSED(uart);
  receive_byte = callback;
}
uint8_t uart_send(bambloo_uart_t *uart, uint8_t *buf, uint8_t len)
{
  UNUSED(uart);
  if (uart_busy) {
    return 1;
  }
  memcpy(sent, buf, len);
  sent_length = len;
  return 0;
}
task_handle_t task_add(short delay, short slice, task_routine_t routine,
                       void *user_data)
{
  UNUSED(delay);
  UNUSED(user_data);
  if (slice) {
    periodic_task = routine;
    return &periodic_task;
  }
  timeout_task = routine;
  return &timeout_task;
}
void task_remove(task_handle_t handle)
{
  if (handle == &timeout_task) {
    timeout_task = 0;
  }
}
static void completed(const gsm_at_response_t *response)
{
  uint8_t i;
  callback_count++;
  result = response->result;
  overflow = response->overflow;
  assert(response->map);
  saved_map = *response->map;
  pair_count = response->map->count;
  result_user_data = response->user_data;
  assert(pair_count <= GSM_AT_MAX_PAIRS);
  for (i = 0; i < pair_count; i++) {
    assert(strlen(response->map->pairs[i].key) < sizeof(keys[i]));
    strcpy(keys[i], response->map->pairs[i].key);
    assert(strlen(response->map->pairs[i].value) < sizeof(values[i]));
    strcpy(values[i], response->map->pairs[i].value);
  }
  assert(gsm_at_send("AT", 100, completed, 0) == GSM_AT_BUSY);
}
static void feed(const char *text)
{
  while (*text) {
    receive_byte((uint8_t)*text++);
  }
}
static void expire(void)
{
  task_routine_t routine = timeout_task;
  assert(routine);
  timeout_task = 0;
  routine(0);
}
static void expect_pair(unsigned int index, const char *key, const char *value)
{
  assert(index < pair_count);
  assert(strcmp(keys[index], key) == 0);
  assert(strcmp(values[index], value) == 0);
}

int main(void)
{
  char command[128];
  char long_line[GSM_AT_VALUE_SIZE + 1];
  int marker;
  unsigned int count;
  unsigned int i;

  gsm_init();
  assert(receive_byte && periodic_task);
  assert(gsm_at_send(0, 100, completed, 0) ==
         GSM_AT_INVALID_ARGUMENT);
  assert(gsm_at_send("", 100, completed, 0) ==
         GSM_AT_INVALID_ARGUMENT);
  assert(gsm_at_send("AT\r", 100, completed, 0) ==
         GSM_AT_INVALID_ARGUMENT);
  assert(gsm_at_send("AT", 0, completed, 0) ==
         GSM_AT_INVALID_ARGUMENT);
  assert(gsm_at_send("AT", 100, 0, 0) ==
         GSM_AT_INVALID_ARGUMENT);
  memset(command, 'A', 127);
  command[127] = '\0';
  assert(gsm_at_send(command, 100, completed, 0) ==
         GSM_AT_INVALID_ARGUMENT);
  command[126] = '\0';
  uart_busy = 1;
  assert(gsm_at_send(command, 100, completed, 0) ==
         GSM_AT_UART_BUSY);
  uart_busy = 0;
  assert(gsm_at_send(command, 100, completed, &marker) == GSM_AT_STARTED);
  assert(sent_length == 128 && sent[126] == '\r' && sent[127] == '\n');
  periodic_task(0);
  assert(sent_length == 128);
  feed(command);
  feed("\r\n+CSQ: 25,99\r\n+CEREG: 0,1\r\n"
       "+MIPCALL: 1,1,\"10.66.178.118\",\"2408:abcd::1\"\r\n");
  assert(callback_count == 0);
  feed("OK\r\n");
  assert(callback_count == 1 && result == GSM_AT_OK && !overflow);
  assert(pair_count == 3 && !timeout_task && result_user_data == &marker);
  expect_pair(0, "+CSQ", "25,99");
  expect_pair(1, "+CEREG", "0,1");
  expect_pair(2, "+MIPCALL", "1,1,\"10.66.178.118\",\"2408:abcd::1\"");

  assert(gsm_at_send("AT+TEST=\"a:b\"", 100, completed, 0) == GSM_AT_STARTED);
  assert(saved_map.count == 3);
  assert(strcmp(saved_map.pairs[0].key, "+CSQ") == 0);
  assert(strcmp(saved_map.pairs[0].value, "25,99") == 0);
  feed("AT+TEST=\"a:b\"\r\nunkeyed line\r\n+VALUE:\t a:b\r\n"
       "+CME ERRORX\r\n");
  assert(callback_count == 1);
  feed("+CME ERROR: 123\r\n");
  assert(callback_count == 2 && result == GSM_AT_ERROR && !overflow);
  assert(pair_count == 2);
  expect_pair(0, "+VALUE", "a:b");
  expect_pair(1, "+CME ERROR", "123");

  assert(gsm_at_send("AT", 100, completed, 0) ==
         GSM_AT_STARTED);
  feed("+CMS ERROR: 3\r\n");
  assert(callback_count == 3 && result == GSM_AT_ERROR && pair_count == 1);
  expect_pair(0, "+CMS ERROR", "3");
  assert(gsm_at_send("AT", 100, completed, 0) ==
         GSM_AT_STARTED);
  feed("ERROR\r\n");
  assert(callback_count == 4 && result == GSM_AT_ERROR && pair_count == 0);

  memset(long_line, 'X', GSM_AT_VALUE_SIZE);
  long_line[GSM_AT_VALUE_SIZE] = '\0';
  assert(gsm_at_send("AT+TEST", 100, completed, 0) ==
         GSM_AT_STARTED);
  feed("AT+TEST\r\n+A:1\r\n+LONG:");
  feed(long_line);
  feed("\r\n");
  assert(callback_count == 4);
  feed("OK\r\n");
  assert(callback_count == 5 && result == GSM_AT_OK && overflow);
  assert(pair_count == 1);
  expect_pair(0, "+A", "1");

  assert(gsm_at_send("AT", 100, completed, 0) == GSM_AT_STARTED);
  feed("+LONG:");
  feed(long_line);
  feed("\r\n+A:1\r\n+B:2\r\nOK\r\n");
  assert(callback_count == 6 && result == GSM_AT_OK && overflow);
  assert(pair_count == 2);
  expect_pair(0, "+A", "1");
  expect_pair(1, "+B", "2");

  assert(gsm_at_send("AT", 100, completed, 0) ==
         GSM_AT_STARTED);
  feed("+CME ERROR: ");
  feed(long_line);
  feed("\r\n");
  assert(callback_count == 7 && result == GSM_AT_ERROR && overflow);
  assert(pair_count == 0);

  assert(gsm_at_send("AT", 100, completed, 0) ==
         GSM_AT_STARTED);
  feed("+CSQ: 25,99\r\npartial");
  expire();
  assert(callback_count == 8 && result == GSM_AT_TIMEOUT && !overflow);
  assert(pair_count == 1);
  expect_pair(0, "+CSQ", "25,99");
  feed("OK\r\n");
  assert(callback_count == 8);

  assert(gsm_at_send("AT", 100, completed, 0) ==
         GSM_AT_STARTED);
  feed("+LONG:");
  feed(long_line);
  expire();
  assert(callback_count == 9 && result == GSM_AT_TIMEOUT && overflow);

  assert(gsm_at_send("AT", 100, completed, 0) == GSM_AT_STARTED);
  feed("OK\r\n");
  assert(callback_count == 10 && result == GSM_AT_OK && !overflow);

  assert(gsm_at_send("AT", 100, completed, 0) ==
         GSM_AT_STARTED);
  for (i = 0; i < GSM_AT_MAX_PAIRS + 1; i++) {
    feed("+A:1\r\n");
  }
  assert(callback_count == 10);
  feed("OK\r\n");
  assert(callback_count == 11 && result == GSM_AT_OK && overflow);
  assert(pair_count == GSM_AT_MAX_PAIRS);
  for (i = 0; i < GSM_AT_MAX_PAIRS; i++) {
    expect_pair(i, "+A", "1");
  }

  assert(gsm_at_send("AT", 100, completed, 0) ==
         GSM_AT_STARTED);
  feed("+ab");
  receive_byte(0);
  feed("cd\r\nOK\r\n");
  assert(callback_count == 12 && result == GSM_AT_OK && overflow);
  assert(pair_count == 0);

  count = callback_count;
  assert(gsm_at_send("AT", 100, completed, 0) == GSM_AT_STARTED);
  long_line[GSM_AT_VALUE_SIZE - 1] = '\0';
  feed("+K:");
  feed(long_line);
  feed("\r\nOK\r\n");
  assert(callback_count == ++count && result == GSM_AT_OK && !overflow);
  assert(pair_count == 1 && strlen(values[0]) == GSM_AT_VALUE_SIZE - 1);

  assert(gsm_at_send("AT", 100, completed, 0) == GSM_AT_STARTED);
  feed("+K:");
  feed(long_line);
  feed("\r\nOK\r\n");
  assert(callback_count == ++count && result == GSM_AT_OK && !overflow);
  assert(pair_count == 1);
  expect_pair(0, "+K", long_line);

  assert(gsm_at_send("AT", 100, completed, 0) == GSM_AT_STARTED);
  long_line[GSM_AT_KEY_SIZE - 2] = '\0';
  feed("+");
  feed(long_line);
  feed(":1\r\n+A:1\r\nOK\r\n");
  assert(callback_count == ++count && result == GSM_AT_OK && !overflow);
  assert(pair_count == 2);
  assert(keys[0][0] == '+');
  assert(strcmp(keys[0] + 1, long_line) == 0);
  assert(strcmp(values[0], "1") == 0);
  expect_pair(1, "+A", "1");

  assert(gsm_at_send("AT", 100, completed, 0) == GSM_AT_STARTED);
  long_line[GSM_AT_KEY_SIZE - 2] = 'X';
  long_line[GSM_AT_KEY_SIZE - 1] = '\0';
  feed("+");
  feed(long_line);
  feed(":1\r\n+A:1\r\nOK\r\n");
  assert(callback_count == ++count && result == GSM_AT_OK && overflow);
  assert(pair_count == 1);
  expect_pair(0, "+A", "1");

  assert(gsm_at_send("AT", 100, completed, 0) == GSM_AT_STARTED);
  feed("+EMPTY:\t \r\n+: value\r\n+VALUE: a: b \r\nunkeyed\r\n"
       "OKAY\r\nERRORX\r\n+CEREG\r\n");
  assert(callback_count == count);
  feed("OK\r\n");
  assert(callback_count == ++count && result == GSM_AT_OK && !overflow);
  assert(pair_count == 3);
  expect_pair(0, "+EMPTY", "");
  expect_pair(1, "+", "value");
  expect_pair(2, "+VALUE", "a: b ");

  assert(gsm_at_send("AT", 100, completed, 0) == GSM_AT_STARTED);
  for (i = 0; i < GSM_AT_MAX_PAIRS; i++) {
    feed("+A:1\r\n");
  }
  feed("+CME ERROR: 7\r\n");
  assert(callback_count == ++count && result == GSM_AT_ERROR && overflow);
  assert(pair_count == GSM_AT_MAX_PAIRS);

  assert(gsm_at_send("AT", 100, completed, 0) == GSM_AT_STARTED);
  feed("+CME ERROR");
  receive_byte(0);
  feed(": 1\r\nOK\r\n");
  assert(callback_count == ++count && result == GSM_AT_OK && overflow);
  assert(pair_count == 0);

  assert(gsm_at_send("AT", 100, completed, 0) == GSM_AT_STARTED);
  feed("OK");
  assert(callback_count == count);
  feed("X\r\nERRORX\r\nOK123456789012345\r\n");
  receive_byte(0);
  feed("OK\r\n");
  assert(callback_count == count);
  feed("ERROR\r\n");
  assert(callback_count == ++count && result == GSM_AT_ERROR && !overflow);

  assert(gsm_at_send("AT", 100, completed, 0) == GSM_AT_STARTED);
  feed("+CME ERROR:");
  assert(callback_count == count);
  feed(" 42\r\n");
  assert(callback_count == ++count && result == GSM_AT_ERROR && !overflow);
  assert(pair_count == 1);
  expect_pair(0, "+CME ERROR", "42");

  assert(gsm_at_send("AT", 100, completed, 0) == GSM_AT_STARTED);
  feed("+KEY");
  assert(callback_count == count);
  feed(": ");
  feed("OK+ERROR:42\r\n");
  feed("+INCOMPLETE\r\nIGNORED+KEY:1\r\n");
  assert(callback_count == count);
  feed("O");
  assert(callback_count == count);
  feed("K\r\n");
  assert(callback_count == ++count && result == GSM_AT_OK && !overflow);
  assert(pair_count == 1);
  expect_pair(0, "+KEY", "OK+ERROR:42");

  count = callback_count;
  periodic_task(0);
  assert(sent_length == 4 && memcmp(sent, "AT\r\n", 4) == 0);
  feed("OK\r\n");
  assert(callback_count == count);
  puts("gsm tests passed");
  return 0;
}
