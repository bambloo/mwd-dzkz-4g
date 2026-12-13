#include "detect.h"
#include "gpio.h"
#include "defines.h"
#include "ledseg.h"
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
static void *display_interval = NULL;

static char current_dis_val = 0;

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

static void displayer(void *param) {
	if (timed_relay_rem_time()) {
		return;
	}
  if (global_error) {
    ledseg_set_err(global_error - 1);
  } else {
		if (current_dis_val < 1) {
			ledseg_set_cur((uint32_t)sqrt(stats[current_dis_val].rms2 * 100) * stats[current_dis_val].c1 / stats[current_dis_val].c2, 0);
		} else {
			ledseg_set_vol((uint32_t)sqrt(stats[current_dis_val].rms2 * 100) * stats[current_dis_val].c1 / stats[current_dis_val].c2, 0);
		}
		current_dis_val += 1;
    if (current_dis_val >= 2) {
      current_dis_val = 0;
    }
  }
	UNUSED(param);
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
//#if DETECT_CHANNEL_CNT > 1
//  if (detect_add_stat(1, detect_load_dac(0xC5))) {
//    error |= 0x02;
//  }
//#endif
//#if DETECT_CHANNEL_CNT > 2
//  if (detect_add_stat(2, detect_load_dac(0xC6))) {
//    error |= 0x04;
//  }
//#endif

#if DETECT_CHANNEL_CNT > 1
  va = detect_load_dac(0xCA);
  vb = detect_load_dac(0xCB);
//  vc = detect_load_dac(0xCC);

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
				
				// AQXD = 0;

        displayer(NULL);
				timed_relay_stop(0);
//      } else {
//				if (error & 0x20) {
//					QYD = 0;
//				} else {
//					QYD = 1;
//				}
//				if (error & 0x40) {
//					GYD = 0;
//				} else {
//					GYD = 1;
//				}
      }
    } else {
//			QYD = 1;
//			GYD = 1;
		}
  }
	UNUSED(param);
}

static void init_stats() {
  memset(stats, 0, sizeof(stats));
  stats[0].min = CUR2ADC(0.5f);
  stats[1].min = VOL2ADC(190L);
//  stats[2].min = CUR2ADC(0.5f);
//  stats[3].min = VOL2ADC(150L);
//#if DETECT_CHANNEL_CNT > 4
//  stats[4].min = VOL2ADC(150L);
//  stats[5].min = VOL2ADC(150L);
//#endif

  stats[0].max = max_cur_val;
  stats[1].max = VOL2ADC(436L);
//  stats[2].max = max_cur_val;
//  stats[3].max = VOL2ADC(400L);
//#if DETECT_CHANNEL_CNT > 4
//  stats[4].max = VOL2ADC(400L);
//  stats[5].max = VOL2ADC(400L);
//#endif

  stats[0].wmin = CUR2ADC(0.5f);
  stats[1].wmin = VOL2ADC(190L);
//  stats[2].wmin = CUR2ADC(0.5f);
//  stats[3].wmin = VOL2ADC(150L);
//#if DETECT_CHANNEL_CNT > 4
//  stats[4].wmin = VOL2ADC(150L);
//  stats[5].wmin = VOL2ADC(150L);
//#endif

  stats[0].wmax = max_cur_val;
  stats[1].wmax = VOL2ADC(436L);
//  stats[2].wmax = max_cur_val;
//  stats[3].wmax = VOL2ADC(400L);
//#if DETECT_CHANNEL_CNT > 4
//  stats[4].wmax = VOL2ADC(400L);
//  stats[5].wmax = VOL2ADC(400L);
//#endif

  stats[0].c1 = 400;
  stats[0].c2 = 2047L;
  stats[1].c1 = 1554L;
  stats[1].c2 = 20470L;
//  stats[2].c1 = 400;
//  stats[2].c2 = 2047L;
//  stats[3].c1 = 198;
//  stats[3].c2 = 2047L;
//#if DETECT_CHANNEL_CNT > 4
//  stats[4].c1 = 1554L;
//  stats[4].c2 = 20470L;
//  stats[5].c1 = 1554L;
//  stats[5].c2 = 20470L;
//#endif
}

void detect_init() {
  ADC_CONTR = 0x80;
  ADCCFG = 0x29; // right align, sysclk / 20 = 2000k
  ADCTIM = 0x3F; // 1 + 2 + 25 + 12 = 50k
  init_stats();
	
  detector_interval = task_add(1, 1, detector, NULL);
}

void detect_display(uint8_t dis) {
  if (dis) {
    if (display_interval) {
			displayer(NULL);
      return;
    }
		current_dis_val = 0;
		displayer(NULL);
    display_interval = task_add(2000, 2000, displayer, NULL);
  } else {
    task_remove(display_interval);
    display_interval = NULL;
  }
}