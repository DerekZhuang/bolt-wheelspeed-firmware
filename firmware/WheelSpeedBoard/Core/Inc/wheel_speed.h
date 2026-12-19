/**
 * @file    wheel_speed.h
 * @brief   Wheel speed from timer input-capture timestamps.
 *
 * No HAL in here, so the same code runs on the board and in the host unit
 * tests (test/). Timestamps are raw 32-bit timer counts at WS_TIMER_HZ.
 *
 * Concurrency: ws_on_edge() runs in the TIM2 capture interrupt and
 * ws_update() runs in the main loop. The caller must run ws_update() with
 * the capture interrupt masked (main.c does this).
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
  WS_SENSOR_1 = 0,   /* J2, PA0, TIM2_CH1 */
  WS_SENSOR_2 = 1,   /* J3, PA1, TIM2_CH2 */
  WS_NUM_SENSORS = 2
} ws_sensor_t;

/* Accepted edge timestamps kept per channel. Bounds how many periods the
 * averaging window can hold. */
#define WS_HISTORY  16u

typedef struct
{
  uint32_t circumference_mm;   /* rolling circumference */
  uint32_t pulses_per_rev;     /* slots/teeth on the target ring */
  uint32_t timer_hz;           /* capture timer tick rate */
  uint32_t avg_window_ticks;   /* averaging window */
  uint32_t stop_timeout_ticks; /* no edge for this long: speed is 0 */
  uint32_t max_speed_kmh;      /* edges faster than this are noise */
} ws_params_t;

typedef struct
{
  /* Fixed after ws_init() */
  ws_params_t p;
  uint32_t min_period_ticks;

  /* Written by ws_on_edge() (interrupt) */
  uint32_t ts[WS_HISTORY];  /* ring buffer of accepted edge timestamps */
  uint8_t  head;            /* index of the newest timestamp */
  uint8_t  count;           /* valid timestamps in ts[], 0..WS_HISTORY */
  uint16_t edge_count;      /* accepted edges since boot, wraps */
  uint16_t glitch_count;    /* rejected edges since boot, wraps */
  bool     glitch_flag;     /* an edge was rejected since the last ws_update() */
} ws_channel_t;

typedef struct
{
  uint16_t speed_ckmh;  /* 0.01 km/h, saturates at 655.35 km/h */
  uint16_t freq_dhz;    /* edge frequency in 0.1 Hz, saturates at 6553.5 Hz */
  bool     glitch;      /* edge(s) rejected since the previous update */
} ws_result_t;

/* Fill a channel from its parameters and clear its history. */
void ws_init(ws_channel_t *ch, const ws_params_t *params);

/* Call once per captured edge with the raw capture value. */
void ws_on_edge(ws_channel_t *ch, uint32_t capture);

/* Compute the current speed. now is the timer count at the time of the call.
 * Also expires the history after the stop timeout. */
void ws_update(ws_channel_t *ch, uint32_t now, ws_result_t *out);

/* SUSPECT check across both wheels. Call once per update with the elapsed
 * time. Returns a bitmask: bit n set means sensor n is suspect. */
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
