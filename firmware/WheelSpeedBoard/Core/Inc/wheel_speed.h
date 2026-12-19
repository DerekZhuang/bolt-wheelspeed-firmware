/*
 * wheel_speed.h
 * wheel speed from tim input capture timestamps
 * no HAL in here so the same code runs on the board + in the host tests (test/)
 * timestamps = raw 32 bit timer counts at WS_TIMER_HZ
 *
 * ws_on_edge() -> tim2 capture isr
 * ws_update()  -> main loop, call it w/ the capture irq masked (main.c does)
 */
#ifndef WHEEL_SPEED_H
#define WHEEL_SPEED_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum
{
  WS_SENSOR_1 = 0,   /* J2 PA0 TIM2_CH1 */
  WS_SENSOR_2 = 1,   /* J3 PA1 TIM2_CH2 */
  WS_NUM_SENSORS = 2
} ws_sensor_t;

/* edge timestamps kept per channel, caps how many periods fit in the window */
#define WS_HISTORY  16u

typedef struct
{
  uint32_t circumference_mm;   /* rolling circumference */
  uint32_t pulses_per_rev;     /* slots on the ring */
  uint32_t timer_hz;           /* capture timer tick rate */
  uint32_t avg_window_ticks;   /* averaging window */
  uint32_t stop_timeout_ticks; /* no edge this long -> 0 */
  uint32_t max_speed_kmh;      /* faster than this = noise */
} ws_params_t;

typedef struct
{
  /* set once in ws_init */
  ws_params_t p;
  uint32_t min_period_ticks;

  /* written in the isr */
  uint32_t ts[WS_HISTORY];  /* ring buffer, good edge timestamps */
  uint8_t  head;            /* newest */
  uint8_t  count;           /* how many valid in ts[] */
  uint16_t edge_count;      /* good edges since boot, wraps */
  uint16_t glitch_count;    /* rejected edges since boot, wraps */
  bool     glitch_flag;     /* rejected something since last ws_update */
} ws_channel_t;

typedef struct
{
  uint16_t speed_ckmh;  /* 0.01 km/h, saturates 655.35 */
  uint16_t freq_dhz;    /* edge freq 0.1hz, saturates 6553.5 */
  bool     glitch;      /* rejected edge(s) since last update */
} ws_result_t;

/* setup channel + clear history */
void ws_init(ws_channel_t *ch, const ws_params_t *params);

/* once per captured edge, raw capture value */
void ws_on_edge(ws_channel_t *ch, uint32_t capture);

/* current speed. now = timer count right now. also times out the history */
void ws_update(ws_channel_t *ch, uint32_t now, ws_result_t *out);

/* suspect check across both wheels, call every update w/ elapsed ms
 * returns bitmask, bit n = sensor n suspect */
typedef struct
{
  uint32_t zero_ms[WS_NUM_SENSORS];
} ws_suspect_t;

uint8_t ws_suspect_update(ws_suspect_t *s,
                          const uint16_t speed_ckmh[WS_NUM_SENSORS],
                          uint32_t dt_ms,
                          uint16_t other_threshold_ckmh,
                          uint32_t hold_ms);

#ifdef __cplusplus
}
#endif

#endif /* WHEEL_SPEED_H */
