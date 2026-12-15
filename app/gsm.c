#include <stdio.h>
#include "string.h"
#include "gsm.h"

#include "task.h"
#include "uart.h"
#include "detect.h"
#include "param.h"
#include "relay.h"
#include "timed-relay.h"

#define GSM_AT_COMMAND_MAX 62
#define GSM_AT_SEND_BUFF_COUNT 8
#define AT_MATCH_CME 0x01
#define AT_MATCH_CMS 0x02
#define AT_ERROR_KEY_LENGTH 10

typedef enum {
  AT_START,
  AT_KEY,
  AT_VALUE,
	AT_END,
  AT_IGNORE,
	AT_RTCP,
} at_parse_state_t;

typedef enum {
	GSM_SBUF_IDLE,
	GSM_SBUF_FILL,
	GSM_SBUF_SEND,
} gsm_sbuf_state_t;

typedef enum {
	GSM_CONN_CLOSED,
	GSM_CONN_CONNECTING,
	GSM_CONN_CONNECTED,
} gsm_conn_state_t;

gsm_at_pair_t at_pair;
gsm_at_response_t completed;

static at_parse_state_t at_state = AT_START;
static int8_t s_cursor = 0;

static void gsm_do_connect();
static void gsm_send_data(const char *buff, uint16_t length);
void data_send_timeout_callback(void *param);

gsm_conn_state_t conn_state = GSM_CONN_CLOSED;

typedef struct at_send_buff {
	uint8_t buff[GSM_AT_COMMAND_MAX + 2];
	gsm_at_callback_t callback;
	gsm_sbuf_state_t stt;
	uint8_t len;
	void *user_data;
	void *timeout;
} at_send_buff_t;

at_send_buff_t at_send_buff[GSM_AT_SEND_BUFF_COUNT] = { 0 };
uint8_t at_send_buff_index = 0;
uint8_t at_sent_buff_index = 0;
uint8_t at_chck_buff_index = 1;
uint8_t at_send_buff_works = 0;


static void* gsm_heartbeat_timeout = NULL;
static void* gsm_status_interval = NULL;
static void* gsm_opening_timeout = NULL;

static char rx_command[32];
static uint8_t rx_length = 0;

static void gsm_timed_reconnect(void* user_data) {
	gsm_do_connect();
	UNUSED(user_data);
}

static void stop_heartbeat() {
	uint8_t i;
	conn_state = GSM_CONN_CLOSED;
	rx_length = 0;
	
	at_send_buff_index = 0;
	at_sent_buff_index = 0;
	at_chck_buff_index = 1;
	at_send_buff_works = 0;
	
	for (i = 0; i < GSM_AT_SEND_BUFF_COUNT; i++) {
		at_send_buff[i].stt = GSM_SBUF_IDLE;
		if (at_send_buff[i].timeout) {
			task_remove(at_send_buff[i].timeout);
			at_send_buff[i].timeout = NULL;
		}
	}
	
	task_remove(gsm_opening_timeout);
	gsm_opening_timeout = NULL;
	task_remove(gsm_heartbeat_timeout);
	gsm_heartbeat_timeout = NULL;
	task_add(3000, 0, gsm_timed_reconnect, 0);
}

void gsm_heartbeat_callback(void* param) {	
	gsm_send_data("b#", 2);
	if (conn_state != GSM_CONN_CONNECTED) {
		stop_heartbeat();
	}
	UNUSED(param);
}

static void at_complete(gsm_at_result_t result)
{
	gsm_at_callback_t callback;
	at_sent_buff_index = at_chck_buff_index;
	at_send_buff[at_sent_buff_index].stt = GSM_SBUF_IDLE;
  callback = at_send_buff[at_sent_buff_index].callback;
	at_send_buff[at_sent_buff_index].callback = 0;
	task_remove(at_send_buff[at_sent_buff_index].timeout);

  completed.result = result;
  completed.user_data = at_send_buff[at_sent_buff_index].user_data;
	if (callback) {
		callback(&completed);
	}

	at_chck_buff_index = (at_sent_buff_index + 1) % GSM_AT_SEND_BUFF_COUNT;
	if (at_send_buff[at_chck_buff_index].stt == GSM_SBUF_FILL) {
		at_send_buff[at_chck_buff_index].stt = GSM_SBUF_SEND;
		uart_send(&global_uart, at_send_buff[at_chck_buff_index].buff,
		          at_send_buff[at_chck_buff_index].len);
	} else {
		at_send_buff_works = 0;
	}
}

uint8_t str_buf[48];

static void on_command() {
	uint8_t index;
	uint16_t minutes = 0;
	switch (rx_command[0]) {
	case 'i':
		if (rx_length != PARAM_GSM_ID_LENGTH + 2 || rx_command[1] != ',') {
			return;
		}
		for (index = 2; index < rx_length; index++) {
			if (rx_command[index] < '0' || rx_command[index] > '9') {
				return;
			}
		}
		param_set_gsm_id(rx_command + 2);
		
		sprintf(str_buf, "i,%s#", param_get_gsm_id());
		gsm_send_data(str_buf, PARAM_GSM_ID_LENGTH + 3);
		break;
	case 'd':
		if (rx_length < 3 || rx_command[1] != ',') {
			break;
		}
		if (rx_command[2] == '0') {
			timed_relay_stop(1);
		} else if (rx_command[2] == '1') {
			for (index = 4; index < rx_length; index++) {
				if (rx_command[index] < '0' || rx_command[index] > '9') {
					return;
				}
				minutes = minutes * 10 + rx_command[index] - '0';
			}
			timed_relay_start_remote(minutes);
		}
		break;
	}
}

static void on_data(const char *input) {
	while (*input) {
		if (*input == '#') {
			if (rx_length < sizeof(rx_command)) {
				rx_command[rx_length] = '\0';
				on_command();
			}
			rx_length = 0;
		} else if (rx_length < sizeof(rx_command)) {
			if (rx_length < sizeof(rx_command) - 1) {
				rx_command[rx_length++] = *input;
			} else {
				rx_length = sizeof(rx_command);
			}
		}
		input++;
	}
}

static void start_heartbeat() {
	conn_state = GSM_CONN_CONNECTED;
	if (!gsm_heartbeat_timeout) {
		gsm_heartbeat_timeout = task_add(1, 10000, gsm_heartbeat_callback, 0);
	}
}

static void on_at_pair() {
	int i = 0;
	uint32_t key, val;
	
	key = *(uint32_t*)at_pair.key;
	if (key == *(uint32_t*)"MIPO") {
		val = *(uint32_t*)(at_pair.value + 1);
		task_remove(gsm_opening_timeout);
		gsm_opening_timeout = NULL;
		if (val == *(uint32_t*)"0,0" || val == *(uint32_t*)"0,80") {
			if ((uint8_t)param_get_gsm_id()[0] == 0xFF) {
				gsm_send_data("i,unknown#", 10);
			} else {
				sprintf(str_buf, "i,%s#", param_get_gsm_id());
				gsm_send_data(str_buf, PARAM_GSM_ID_LENGTH + 3);
			}
			start_heartbeat();
		} else {
			stop_heartbeat();
		}
	}
	else if (key == *(uint32_t*)"MIPS"){
		task_refresh(gsm_heartbeat_timeout);
	}
	else if (key == *(uint32_t*)"MIPC"){
		if (((uint32_t*)at_pair.key + 1) == *(uint32_t*)"LOSE") {
			stop_heartbeat();
		}
	}
	else if (key == *(uint32_t*)"MIPU"){
		val = *(uint32_t*)(at_pair.value + 2);
		if (val == *(uint32_t*)"disc") {
			stop_heartbeat();
		} else if (val == *(uint32_t*)"rtcp") {
			if (at_pair.value[11] != ',') {
				on_data((const char *)&at_pair.value[13]);
			} else {
				on_data((const char *)&at_pair.value[12]);
			}
			
			at_state = AT_START;
		}
	} else if (key == *(uint32_t*)"CME ") {
		at_complete(GSM_AT_ERROR);
	}
}

static void byte_callback(uint8_t byte) {
	if (at_state == AT_START) {
		if (byte == '\r' || byte == '\n') {
			return;
		} else if (byte == '>') {
			at_complete(GSM_AT_OK);
		} else if (byte == '+') {
			at_state = AT_KEY;
			s_cursor = 0;
		}
		else if (byte == 'O') {
			at_state = AT_END;
			completed.result = GSM_AT_OK;
		}
		else if (byte == 'E') {
			at_state = AT_END;
			completed.result = GSM_AT_ERROR;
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
			at_complete(completed.result);
		}
	}
}

void data_send_timeout_callback(void* param) {
	stop_heartbeat();
	UNUSED(param);
}

gsm_at_start_result_t gsm_at_send_len(const char *command, short len,
                                  gsm_at_callback_t callback, void *user_data)
{
  uint8_t length = 0;
	at_send_buff_index = (at_send_buff_index + 1) % GSM_AT_SEND_BUFF_COUNT;
	if (at_send_buff[at_send_buff_index].stt != GSM_SBUF_IDLE) {
		return GSM_AT_BUSY;
	}
	
	memcpy(at_send_buff[at_send_buff_index].buff, command, len);
	
	at_send_buff[at_send_buff_index].user_data = user_data;
	at_send_buff[at_send_buff_index].callback = callback;
	at_send_buff[at_send_buff_index].timeout = task_add(1000, 0, (task_routine_t)data_send_timeout_callback, (void*)at_send_buff_index);

	if (at_send_buff_works) {
		at_send_buff[at_send_buff_index].stt = GSM_SBUF_FILL;
		at_send_buff[at_send_buff_index].len = len;
	} else {
		at_send_buff_works = 1;
		uart_send(&global_uart, at_send_buff[at_send_buff_index].buff, len);
		at_send_buff[at_send_buff_index].stt = GSM_SBUF_SEND;
	}
	
  return GSM_AT_STARTED;
}

gsm_at_start_result_t gsm_at_send(const char *command, short timeout_ms,
                                  gsm_at_callback_t callback, void *user_data)
{
  uint8_t length = 0;
	at_send_buff_index = (at_send_buff_index + 1) % GSM_AT_SEND_BUFF_COUNT;
	if (at_send_buff[at_send_buff_index].stt != GSM_SBUF_IDLE) {
		return GSM_AT_BUSY;
	}

  while (command[length]) {
    at_send_buff[at_send_buff_index].buff[length] = (uint8_t)command[length];
    length++;
  }

  at_send_buff[at_send_buff_index].buff[length++] = '\r';
  at_send_buff[at_send_buff_index].buff[length++] = '\n';
	
	at_send_buff[at_send_buff_index].user_data = user_data;
	at_send_buff[at_send_buff_index].callback = callback;
	at_send_buff[at_send_buff_index].timeout = task_add(1000, 0, (task_routine_t)data_send_timeout_callback, (void*)at_send_buff_index);

	if (at_send_buff_works) {
		at_send_buff[at_send_buff_index].stt = GSM_SBUF_FILL;
		at_send_buff[at_send_buff_index].len = length;
	} else {
		at_send_buff_works = 1;
		uart_send(&global_uart, at_send_buff[at_send_buff_index].buff, length);
		at_send_buff[at_send_buff_index].stt = GSM_SBUF_SEND;
	}
	
	UNUSED(timeout_ms);
  return GSM_AT_STARTED;
}

static void gsm_at_opening_timeout_callback(void* param) {
	gsm_opening_timeout = NULL;
	stop_heartbeat();
	UNUSED(param);
}

static void gsm_at_opening_callback(const gsm_at_response_t *response) {
	if (response->result == GSM_AT_ERROR) {
		stop_heartbeat();
	} else if (conn_state == GSM_CONN_CONNECTING) {
		gsm_opening_timeout = task_add(5000, 0, gsm_at_opening_timeout_callback, 0);
	}
}

static void gsm_at_closed_callback(const gsm_at_response_t *response) {
	gsm_at_send("AT+MIPOPEN=0,\"TCP\",\"47.107.28.40\",19980", 900, gsm_at_opening_callback, 0);
	conn_state = GSM_CONN_CONNECTING;
	UNUSED(response);
}

//static void gsm_at_cpin_callback(const gsm_at_response_t *response)
//{
//	gsm_at_send("AT+CSQ", 900, gsm_at_connected_callback, 0);
//}

static void gsm_do_connect() {
	gsm_at_send("AT+MIPCLOSE=0", 900, gsm_at_closed_callback, 0);
}

//static void gsm_at_mipcfg_callback(const gsm_at_response_t *response)
//{
//	if (response->result == GSM_AT_OK) {
//		gsm_do_connect();
//	}
//}

//static void gsm_at_mipcall_callback(const gsm_at_response_t *response)
//{
//	if (response->result == GSM_AT_OK) {
//		gsm_at_send("AT+MIPCFG=\"encoding\",0", 900, gsm_at_mipcfg_callback, 0);
//	}
//}

//static void gsm_at_cereg_callback(const gsm_at_response_t *response)
//{
//	if (response->result == GSM_AT_OK) {
//		gsm_at_send("AT+MIPCALL?", 900, gsm_at_mipcall_callback, 0);
//	}
//}

//static void gsm_at_csq_callback(const gsm_at_response_t *response)
//{
//	if (response->result == GSM_AT_OK) {
//		gsm_at_send("AT+CEREG?", 900, gsm_at_cereg_callback, 0);
//	}
//}



//static void gsm_at_callback(const gsm_at_response_t *response)
//{
//	if (response->result == GSM_AT_OK) {
//		gsm_at_send("AT+CPIN?", 900, gsm_at_cpin_callback, 0);
//	}
//}

static char tcp_send_buff[128];
static void gsm_send_data(const char *buff, uint16_t length) {
	uint8_t len;
	uint8_t next = (at_send_buff_index + 1) % GSM_AT_SEND_BUFF_COUNT;
	uint8_t after_next = (at_send_buff_index + 2) % GSM_AT_SEND_BUFF_COUNT;
	if (at_send_buff[next].stt != GSM_SBUF_IDLE ||
	    at_send_buff[after_next].stt != GSM_SBUF_IDLE) {
		return;
	}
	len = sprintf(tcp_send_buff, "AT+MIPSEND=0,%u", length);
	gsm_at_send(tcp_send_buff, 900, 0, 0);
	gsm_at_send_len(buff, length, 0, 0); 
}

void gsm_init(void)
{
	uart_init(&global_uart);
	uart_set_callback(&global_uart, byte_callback);
	gsm_do_connect();	
}

void gsm_send_status(uint16_t status, int32_t vol_variance, int32_t cur_variance, uint8_t error, uint16_t remaining_seconds) {
	uint8_t len;
	if (conn_state != GSM_CONN_CONNECTED) {
		return;
	}
	len = sprintf(str_buf, "s,%u,%ld,%ld,%u,%u#", status, vol_variance, cur_variance, (unsigned int)error, remaining_seconds);
	gsm_send_data(str_buf, len);
}

static void gsm_report_status(void *param) {
	if (conn_state != GSM_CONN_CONNECTED) {
		return;
	}
	gsm_send_status(relay_closed(), detect_get_variance(1), detect_get_variance(0), global_error, timed_relay_remaining_seconds());
	UNUSED(param);
}

void gsm_start_status_reporting(void) {
	if (!gsm_status_interval) {
		gsm_status_interval = task_add(1000, 1000, gsm_report_status, NULL);
	}
}