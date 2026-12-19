/**
 * @file    wheel_speed.c
 * @brief   Wheel speed from timer input-capture timestamps.
 *
 * Method: the timer latches the count on every sensor edge. Speed comes from
 * the time between edges (period measurement), not from counting edges in a
 * fixed window, which is too coarse at low speed. Each update averages the
 * edges inside WS_AVG_WINDOW_US, so it uses many edges at high speed and at
 * least one period at low speed.
 *
 * When edges stop, the reported speed falls smoothly instead of holding the
 * last value: if the gap since the newest edge is already longer than the
 * average period, the wheel can be going no faster than one pulse per that
 * gap, so that bound is reported. After the stop timeout it reads 0.
 */
#include "wheel_speed.h"

#include <stddef.h>

static uint8_t ring_index(uint8_t head, uint8_t back)
{
  return (uint8_t)((head + WS_HISTORY - back) % WS_HISTORY);
}

static uint64_t div_round_u64(uint64_t num, uint64_t den)
{
  return (num + den / 2u) / den;
}

static uint16_t sat_u16(uint64_t v)
{
  return (v > 0xFFFFu) ? 0xFFFFu : (uint16_t)v;
}

/* 0.01 km/h for `pulses` edges spread over `ticks` timer counts.
 * v [m/s] = pulses * (C_mm / 1000 / N) / (ticks / f)
 * v [0.01 km/h] = v [m/s] * 360 */
static uint64_t speed_ckmh(const ws_params_t *p, uint32_t pulses, uint32_t ticks)
{
  uint64_t num = (uint64_t)pulses * p->circumference_mm * p->timer_hz * 36u;
  uint64_t den = (uint64_t)p->pulses_per_rev * ticks * 100u;
  return div_round_u64(num, den);
}

/* 0.1 Hz edge frequency */
static uint64_t freq_dhz(const ws_params_t *p, uint32_t pulses, uint32_t ticks)
{
  return div_round_u64((uint64_t)pulses * p->timer_hz * 10u, ticks);
}

void ws_init(ws_channel_t *ch, const ws_params_t *params)
{
  ch->p = *params;

  /* Shortest believable period: one pulse at max_speed_kmh.
   * t [s] = (C_mm / 1000 / N) / (kmh / 3.6) */
  uint64_t num = (uint64_t)params->timer_hz * params->circumference_mm * 36u;
  uint64_t den = (uint64_t)params->pulses_per_rev * params->max_speed_kmh * 10000u;
  uint64_t min_period = (den != 0u) ? (num / den) : 0u;
  ch->min_period_ticks = (min_period == 0u) ? 1u : (uint32_t)min_period;

  for (size_t i = 0; i < WS_HISTORY; i++)
  {
    ch->ts[i] = 0u;
  }
  ch->head = 0u;
  ch->count = 0u;
  ch->edge_count = 0u;
  ch->glitch_count = 0u;
  ch->glitch_flag = false;
}

void ws_on_edge(ws_channel_t *ch, uint32_t capture)
{
  if (ch->count != 0u)
  {
    /* Unsigned subtraction handles the 32-bit timer wrapping. */
    uint32_t period = capture - ch->ts[ch->head];
    if (period < ch->min_period_ticks)
    {
      /* Too fast to be a real slot. Keep the last good edge as the
       * reference so the next real edge still measures a full period. */
      ch->glitch_count++;
      ch->glitch_flag = true;
      return;
    }
  }

  ch->head = (uint8_t)((ch->head + 1u) % WS_HISTORY);
  ch->ts[ch->head] = capture;
  if (ch->count < WS_HISTORY)
  {
    ch->count++;
  }
  ch->edge_count++;
}

void ws_update(ws_channel_t *ch, uint32_t now, ws_result_t *out)
{
  out->speed_ckmh = 0u;
  out->freq_dhz = 0u;
  out->glitch = ch->glitch_flag;
  ch->glitch_flag = false;

  if (ch->count == 0u)
  {
    return;
  }

  uint32_t newest = ch->ts[ch->head];
  uint32_t since = now - newest;

  if (since > ch->p.stop_timeout_ticks)
  {
    /* Stopped. Clearing the history also stops a stale timestamp from
     * looking recent again once the 32-bit counter wraps. */
    ch->count = 0u;
    return;
  }

  if (ch->count < 2u)
  {
    return;   /* first edge after a stop: no period yet */
  }

  /* Walk back from the newest edge while still inside the window. Always
   * use at least one period. */
  uint32_t pulses = 1u;
  uint32_t oldest = ch->ts[ring_index(ch->head, 1u)];
  for (uint8_t back = 2u; back < ch->count; back++)
  {
    uint32_t t = ch->ts[ring_index(ch->head, back)];
    if ((uint32_t)(newest - t) > ch->p.avg_window_ticks)
    {
      break;
    }
    oldest = t;
    pulses = back;
  }
  uint32_t span = newest - oldest;

  uint64_t speed = speed_ckmh(&ch->p, pulses, span);
  uint64_t freq = freq_dhz(&ch->p, pulses, span);

  /* Decelerating or stopping: the gap since the newest edge is longer than
   * the average period, so cap at one pulse per that gap. */
  if ((uint64_t)since * pulses > span)
  {
    uint64_t speed_cap = speed_ckmh(&ch->p, 1u, since);
    uint64_t freq_cap = freq_dhz(&ch->p, 1u, since);
    if (speed_cap < speed)
    {
      speed = speed_cap;
    }
    if (freq_cap < freq)
    {
      freq = freq_cap;
    }
  }

  out->speed_ckmh = sat_u16(speed);
  out->freq_dhz = sat_u16(freq);
}

uint8_t ws_suspect_update(ws_suspect_t *s,
                          const uint16_t speed_ckmh[WS_NUM_SENSORS],
                          uint32_t dt_ms,
                          uint16_t other_threshold_ckmh,
                          uint32_t hold_ms)
{
  uint8_t mask = 0u;
  for (uint32_t i = 0u; i < WS_NUM_SENSORS; i++)
  {
    uint32_t other = (i + 1u) % WS_NUM_SENSORS;
    if ((speed_ckmh[i] == 0u) && (speed_ckmh[other] >= other_threshold_ckmh))
    {
      uint32_t t = s->zero_ms[i] + dt_ms;
      s->zero_ms[i] = (t < s->zero_ms[i]) ? UINT32_MAX : t;
    }
    else
    {
      s->zero_ms[i] = 0u;
    }
    if (s->zero_ms[i] >= hold_ms)
    {
      mask |= (uint8_t)(1u << i);
    }
  }
  return mask;
}
