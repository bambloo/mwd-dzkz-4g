#include "gsm.h"

#include "task.h"
#include "uart.h"

#define GSM_AT_COMMAND_MAX 126
#define AT_MATCH_CME 0x01
#define AT_MATCH_CMS 0x02
#define AT_ERROR_KEY_LENGTH 10

typedef enum {
  AT_START,
  AT_KEY,
  AT_VALUE,
	AT_END,
  AT_IGNORE
} at_parse_state_t;

static task_handle_t gsm_start_task;
static task_handle_t at_timeout_task;

static gsm_at_callback_t at_callback = NULL;

static void *at_user_data;
static gsm_at_pair_t at_pair;
gsm_at_response_t completed;

static at_parse_state_t at_state;
static int8_t p_cursor = -1;
static int8_t s_cursor = 0;

static uint8_t at_command[GSM_AT_COMMAND_MAX + 2];

static void at_complete(gsm_at_result_t result)
{
  gsm_at_callback_t callback = at_callback;
	at_callback = 0;

  if (at_timeout_task) {
    task_remove(at_timeout_task);
    at_timeout_task = 0;
  }
  completed.result = result;
  completed.user_data = at_user_data;
  callback(&completed);
}

static void on_at_pair() {
	int i = 0;
	if (*(uint16_t*)at_pair.key == *(uint16_t*)"CSQ") {
		i = 1;
		return;
	}
}

static void at_timeout(void *user_data)
{
  UNUSED(user_data);
  at_timeout_task = 0;
  at_complete(GSM_AT_TIMEOUT);
}

static void byte_callback(uint8_t byte) {
	if (!at_callback) {
		return;
	}

	if (at_state == AT_START) {
		if (byte == '\r' || byte == '\n') {
			return;
		}
		else if (byte == '+') {
			at_state = AT_KEY;
			p_cursor += 1;
			s_cursor = 0;
		}
		else if (byte == 'O') {
			at_state = AT_END;
			at_complete(GSM_AT_OK);
		}
		else if (byte == 'E') {
			at_state = AT_END;
			at_complete(GSM_AT_ERROR);
		}
	}
	else if (at_state == AT_KEY) {
		if (byte == '\r' || byte == '\n') {
			at_pair.key[s_cursor] = '\0';
			at_state = AT_START;
		}
		else if (byte == ':') {
			at_pair.key[s_cursor] = '\0';
			s_cursor = 0;
			at_state = AT_VALUE;
		}
		else {
			at_pair.key[s_cursor++] = byte;
		}
	}
	else if (at_state == AT_VALUE) {
		if (byte == '\r' || byte == '\n') {
			at_pair.value[s_cursor] = '\0';
			at_state = AT_START;
			on_at_pair();
		}
		else {
			at_pair.value[s_cursor++] = byte;
		}
	}
	else if (at_state == AT_END) {
		if (byte == '\r' || byte == '\n') {
			at_state = AT_START;
		}
	}
}

gsm_at_start_result_t gsm_at_send(const char *command, short timeout_ms,
                                  gsm_at_callback_t callback, void *user_data)
{
  uint8_t length = 0;

  if (at_callback) {
    return GSM_AT_BUSY;
  }
  if (!command || timeout_ms <= 0 || !callback) {
    return GSM_AT_INVALID_ARGUMENT;
  }
  while (command[length]) {
    at_command[length] = (uint8_t)command[length];
    length++;
  }

  at_command[length] = '\r';
  at_command[length + 1] = '\n';
	
  if (uart_send(&global_uart, at_command, length + 2) != 0) {
    return GSM_AT_UART_BUSY;
  }

	p_cursor = -1;
  at_user_data = user_data;
  at_callback = callback;
	at_state = AT_START;
  at_timeout_task = task_add(timeout_ms, 0, at_timeout, 0);
  return GSM_AT_STARTED;
}

static void gsm_at_connected_callback(const gsm_at_response_t *response) {

}

static void gsm_at_mipcall_callback(const gsm_at_response_t *response)
{
	if (response->result == GSM_AT_OK) {
		gsm_at_send("AT+MIPOPEN=0,\"TCP\",\"47.107.28.40\",19980", 900, gsm_at_mipcall_callback, 0);
	}
}

static void gsm_at_cereg_callback(const gsm_at_response_t *response)
{
	if (response->result == GSM_AT_OK) {
		gsm_at_send("AT+MIPCALL?", 900, gsm_at_mipcall_callback, 0);
	}
}

static void gsm_at_csq_callback(const gsm_at_response_t *response)
{
	if (response->result == GSM_AT_OK) {
		gsm_at_send("AT+CEREG?", 900, gsm_at_cereg_callback, 0);
	}
}

static void gsm_at_cpin_callback(const gsm_at_response_t *response)
{
	if (response->result == GSM_AT_OK) {
		gsm_at_send("AT+CSQ", 900, gsm_at_csq_callback, 0);
	}
}

static void gsm_at_callback(const gsm_at_response_t *response)
{
	if (response->result == GSM_AT_OK) {
		gsm_at_send("AT+CPIN?", 900, gsm_at_cpin_callback, 0);
	}
}

void gsm_init(void)
{
	uart_init(&global_uart);
	uart_set_callback(&global_uart, byte_callback);
	gsm_at_send("AT", 900, gsm_at_callback, 0);	
}