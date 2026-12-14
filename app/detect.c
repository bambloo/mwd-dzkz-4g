#include "detect.h"
#include "display.h"
#include "gpio.h"
#include "defines.h"
#include "relay.h"
#include "stc8h.h"
#include "string.h"
#include "task.h"
#include "param.h"
#include "timed-relay.h"

#define DETECT_CHANNEL_CNT 2
#define DETECT_STATIC_CNT 40

#define VOL2ADC(v) ((uint32_t)(v * v * 1.3169915f))
#define CUR2ADC(i) ((uint32_t)(i * i * 26.188806f))

typedef struct {
  int16_t val[DETECT_STATIC_CNT];
  int32_t sum_x;
  int32_t sum_x2;
  int32_t rms2;

  int8_t idx;
  uint8_t pin;
  uint32_t c1;
  uint32_t c2;
  uint32_t wmin;
  uint32_t wmax;
  uint32_t max;
  uint32_t min;
} adc_stat_t;

uint32_t max_cur_val = CUR2ADC(50.0f);

adc_stat_t xdata stats[DETECT_CHANNEL_CNT];
uint16_t data sample_cnt = 0;

static void *detector_interval = NULL;

//void detect_curr_togg() {
//  max_cur_val = CUR2ADC(50);

//  stats[0].max = max_cur_val;
//  stats[1].max = max_cur_val;
//  stats[2].max = max_cur_val;
//}

static int16_t detect_load_dac(uint8_t reg) {
  ADC_CONTR = reg;
  while (!(ADC_CONTR & 0x20))
    ;
  ADC_CONTR &= ~0x20;
  return ((int16_t)(ADC_RES << 8) | (int16_t)ADC_RESL) >> 1;
}

static uint16_t sqrt(uint32_t v) {
  uint32_t data ct = v, data pt;
  if (v <= 1) {
    return v;
  }
  do {
    pt = ct;
    ct = (ct + v / ct) >> 1;
  } while (ct < pt);
  return ct;
}

static uint8_t detect_add_stat(uint8_t chn, int32_t new_val) {
  static int32_t x2;
  static int32_t old_val;

  old_val = stats[chn].val[stats[chn].idx];
  x2 = old_val * old_val;

  stats[chn].sum_x2 -= x2;
  x2 = new_val * new_val;
  stats[chn].sum_x2 += x2;

  stats[chn].sum_x -= old_val;
  stats[chn].sum_x += new_val;
  stats[chn].val[stats[chn].idx] = new_val;

  stats[chn].idx++;
  if (stats[chn].idx >= DETECT_STATIC_CNT) {
    stats[chn].idx = 0;
  }

  stats[chn].rms2 = (stats[chn].sum_x2 * DETECT_STATIC_CNT -
                     stats[chn].sum_x * stats[chn].sum_x) /
                    (DETECT_STATIC_CNT * DETECT_STATIC_CNT);
  if (stats[chn].rms2 < stats[chn].min) {
    return 1;
  } else if (stats[chn].rms2 < stats[chn].wmin) {
    return 2;
  } else if (stats[chn].rms2 > stats[chn].max) {
    return 4;
	} else if (stats[chn].rms2 > stats[chn].wmax) {
    return 3;
	}
  return 0;
}

uint16_t detect_get_value(uint8_t channel) {
  return (uint32_t)sqrt(stats[channel].rms2 * 100) * stats[channel].c1 / stats[channel].c2;
}

static void detector(void *param) {
  static int16_t va, vb;
  static uint8_t error = 0, status, warn = 0;

  error = 0;
  warn = 0;
#if DETECT_CHANNEL_CNT > 0
  if (detect_add_stat(0, detect_load_dac(0xC4))) {
    error |= 0x01;
  }
#endif

#if DETECT_CHANNEL_CNT > 1
  va = detect_load_dac(0xCA);
  vb = detect_load_dac(0xCB);

  status = detect_add_stat(1, va - vb);

  if (status) {
    if (status == 1) {
      error |= 0x08;
    } else if (status == 4) {
      error |= 0x10;
    } else if (status == 2) {
      error |= 0x20;
    } else if (status == 3) {
      error |= 0x40;
    }
  }

//  status = detect_add_stat(4, vb - vc);
//  if (status) {
//    if (status == 1) {
//      error |= 0x08;
//    } else if (status == 4) {
//      error |= 0x10;
//    } else if (status == 2) {
//      error |= 0x20;
//    } else if (status == 3) {
//      error |= 0x40;
//    }
//  }

//  status = detect_add_stat(5, vc - va);
//  if (status) {
//    if (status == 1) {
//      error |= 0x08;
//    } else if (status == 4) {
//      error |= 0x10;
//    } else if (status == 2) {
//      error |= 0x20;
//    } else if (status == 3) {
//      error |= 0x40;
//    }
//  }
#endif
  if (GZD) {
    return;
  }
	
  if (sample_cnt < (DETECT_STATIC_CNT * 3)) {
    sample_cnt += 1;
  } else {
    if (error) {
      if (error & 0x1F) {
        if (error & 0x01) {
          global_error = 2;
        }
        if (error & 0x02) {
          global_error = 3;
        }
        if (error & 0x04) {
          global_error = 4;
        }
        if ((error & 0x07) == 0x07) {
          global_error = 1;
        }

        if (error & 0x08) {
          global_error = 6;
        }
        if (error & 0x10) {
          global_error = 5;
        }
				
				AQXD = 0;

        display_refresh();
				timed_relay_stop(0);
      }
    } else {
		}
  }
	UNUSED(param);
}

static void init_stats() {
  memset(stats, 0, sizeof(stats));
  stats[0].min = CUR2ADC(0.5f);
  stats[1].min = VOL2ADC(190L);

  stats[0].max = max_cur_val;
  stats[1].max = VOL2ADC(436L);

  stats[0].wmin = CUR2ADC(0.5f);
  stats[1].wmin = VOL2ADC(190L);

  stats[0].wmax = max_cur_val;
  stats[1].wmax = VOL2ADC(436L);

  stats[0].c1 = 400;
  stats[0].c2 = 2047L;
  stats[1].c1 = 1554L;
  stats[1].c2 = 20470L;
}

void detect_init() {
  ADC_CONTR = 0x80;
  ADCCFG = 0x29; // right align, sysclk / 20 = 2000k
  ADCTIM = 0x3F; // 1 + 2 + 25 + 12 = 50k
  init_stats();
	
  detector_interval = task_add(1, 1, detector, NULL);
}
