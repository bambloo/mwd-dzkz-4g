#ifndef _GSM_H_
#define _GSM_H_

#include "defines.h"

typedef enum {
  GSM_AT_OK,
  GSM_AT_ERROR,
  GSM_AT_TIMEOUT
} gsm_at_result_t;

typedef enum {
  GSM_AT_STARTED,
  GSM_AT_BUSY,
  GSM_AT_INVALID_ARGUMENT,
  GSM_AT_UART_BUSY
} gsm_at_start_result_t;

#define GSM_AT_MAX_PAIRS 4
#define GSM_AT_KEY_SIZE 32
#define GSM_AT_VALUE_SIZE 96

typedef struct {
  char key[GSM_AT_KEY_SIZE];
  char value[GSM_AT_VALUE_SIZE];
} gsm_at_pair_t;

typedef struct {
  gsm_at_pair_t pairs[GSM_AT_MAX_PAIRS];
  uint8_t count;
} gsm_at_map_t;

typedef struct {
  gsm_at_result_t result;
  const gsm_at_map_t *map;
  uint8_t overflow;
  void *user_data;
} gsm_at_response_t;

typedef void (*gsm_at_callback_t)(const gsm_at_response_t *response);

/* Initializes UART and retains the existing one-second AT test poll. */
void gsm_init(void);

/*
 * Call after gsm_init, with task_check and uart_check running in the main loop.
 * Starts one command without blocking. command must be nonempty, contain no
 * CR/LF and be at most 126 bytes; CR/LF is appended automatically.
 * timeout_ms is 1..32767. Each pair stores its key and value in fixed arrays.
 * The callback runs exactly once from task_check/uart_check, not an interrupt.
 * Lines beginning with '+' and containing ':' are parsed as key/value pairs:
 * "+CSQ: 25,99" gives key "+CSQ" and value "25,99". Other lines are
 * ignored except exact "OK" and "ERROR" final responses. Unsolicited '+'
 * lines received while waiting are included as well. Extended errors
 * (+CME ERROR and +CMS ERROR) are included as a pair and end the command
 * with GSM_AT_ERROR.
 * At most GSM_AT_MAX_PAIRS complete lines are stored; overflow is set if the
 * pair limit, key capacity, or value capacity is exceeded, or a '+' line
 * contains a NUL byte. Capacities include the terminating NUL. Overlong lines are
 * discarded rather than truncated.
 * Incomplete lines at timeout are discarded. result still reports the final
 * modem status or timeout even when overflow is set.
 * The response structure and map are valid only during the callback. Copy the
 * map by value to retain its contents after the callback.
 * Starting a new command from the callback returns GSM_AT_BUSY.
 * Prompt-driven and data-mode commands (such as AT+CMGS) are not supported.
 * Late modem responses after a timeout cannot be associated reliably with a
 * subsequent command; callers must allow the modem to resynchronize.
 */
gsm_at_start_result_t gsm_at_send(const char *command, short timeout_ms,
                                  gsm_at_callback_t callback, void *user_data);

void gsm_start_status_reporting(void);
void gsm_send_status(uint16_t status, int32_t vol_variance, int32_t cur_variance, uint8_t error, uint16_t remaining_seconds);

#endif