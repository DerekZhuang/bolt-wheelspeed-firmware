/*
 * Host unit tests for the parts of the firmware that do not touch hardware:
 * wheel_speed.c (speed math, filtering, timeouts) and can_msgs.c (byte
 * layout). Run with `make -C test`.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "can_msgs.h"
#include "wheel_speed.h"

static int g_checks;
static int g_failures;

#define CHECK(cond) do { \
    g_checks++; \
    if (!(cond)) { g_failures++; \
      printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } \
  } while (0)

#define CHECK_NEAR(actual, expected, tol) do { \
    long a_ = (long)(actual), e_ = (long)(expected), t_ = (long)(tol); \
    g_checks++; \
    if (labs(a_ - e_) > t_) { g_failures++; \
      printf("  FAIL %s:%d: %s = %ld, expected %ld +/- %ld\n", \
             __FILE__, __LINE__, #actual, a_, e_, t_); } \
  } while (0)

/* Same values as the placeholders in app_config.h. */
static ws_params_t default_params(void)
{
  ws_params_t p = {
    .circumference_mm = 1885u,
    .pulses_per_rev = 40u,
    .timer_hz = 1000000u,
    .avg_window_ticks = 20000u,
    .stop_timeout_ticks = 500000u,
    .max_speed_kmh = 300u,
  };
  return p;
}

/* Period in microseconds for a speed, using the same physics as the code. */
static double period_us_for(const ws_params_t *p, double kmh)
{
  double metres_per_pulse = (p->circumference_mm / 1000.0) / p->pulses_per_rev;
  return metres_per_pulse / (kmh / 3.6) * 1e6;
}

/* Feed `n` evenly spaced edges starting at `start`. Returns the last edge. */
static uint32_t feed_edges(ws_channel_t *ch, uint32_t start, double period, int n)
{
  uint32_t last = start;
  for (int k = 0; k < n; k++)
  {
    last = start + (uint32_t)(k * period + 0.5);
    ws_on_edge(ch, last);
  }
  return last;
}

static void test_min_period(void)
{
  ws_params_t p = default_params();
  ws_channel_t ch;
  ws_init(&ch, &p);
  /* 47.125 mm per pulse at 300 km/h = 565.5 us */
  CHECK_NEAR(ch.min_period_ticks, 565, 1);
}

static void test_no_edges_reads_zero(void)
{
  ws_params_t p = default_params();
  ws_channel_t ch;
  ws_result_t r;
  ws_init(&ch, &p);
  ws_update(&ch, 123456u, &r);
  CHECK(r.speed_ckmh == 0u);
  CHECK(r.freq_dhz == 0u);
  CHECK(!r.glitch);

  ws_on_edge(&ch, 1000u);
  ws_update(&ch, 1100u, &r);
  CHECK(r.speed_ckmh == 0u);   /* one edge is not a period yet */
}

static void test_constant_speeds(void)
{
  static const double speeds_kmh[] = { 2.0, 10.0, 60.0, 120.0, 250.0 };
  ws_params_t p = default_params();

  for (size_t i = 0; i < sizeof speeds_kmh / sizeof speeds_kmh[0]; i++)
  {
    ws_channel_t ch;
    ws_result_t r;
    ws_init(&ch, &p);
    double period = period_us_for(&p, speeds_kmh[i]);
    uint32_t last = feed_edges(&ch, 5000u, period, 30);
    ws_update(&ch, last + 50u, &r);

    long expected_ckmh = (long)(speeds_kmh[i] * 100.0 + 0.5);
    long expected_dhz = (long)(1e7 / period + 0.5);
    /* 1 us timestamp rounding, worst at high speed with few pulses */
    CHECK_NEAR(r.speed_ckmh, expected_ckmh, expected_ckmh / 500 + 2);
    CHECK_NEAR(r.freq_dhz, expected_dhz, expected_dhz / 500 + 2);
  }
}

/* The capture timer is 32-bit and wraps every ~71.6 minutes. */
static void test_timer_wraparound(void)
{
  ws_params_t p = default_params();
  ws_channel_t ch;
  ws_result_t r;
  ws_init(&ch, &p);
  double period = period_us_for(&p, 60.0);
  uint32_t start = 0xFFFFFFFFu - 20000u;          /* wraps after ~7 edges */
  uint32_t last = feed_edges(&ch, start, period, 20);
  CHECK(last < start);                            /* really did wrap */
  ws_update(&ch, last + 50u, &r);
  CHECK_NEAR(r.speed_ckmh, 6000, 15);
}

/* When the edges stop, the speed should fall, never rise, and reach 0. */
static void test_decay_then_stop(void)
{
  ws_params_t p = default_params();
  ws_channel_t ch;
  ws_result_t r;
  ws_init(&ch, &p);
  double period = period_us_for(&p, 30.0);        /* ~5655 us */
  uint32_t last = feed_edges(&ch, 1000u, period, 20);

  ws_update(&ch, last + 100u, &r);
  uint16_t steady = r.speed_ckmh;
  CHECK_NEAR(steady, 3000, 10);

  uint16_t prev = steady;
  int saw_lower = 0;
  for (uint32_t gap = 10000u; gap <= 500000u; gap += 10000u)
  {
    ws_update(&ch, last + gap, &r);
    CHECK(r.speed_ckmh <= prev);
    if (r.speed_ckmh < steady) { saw_lower = 1; }
    prev = r.speed_ckmh;
  }
  CHECK(saw_lower);
  CHECK(prev > 0u);                               /* not yet timed out at 500 ms */

  ws_update(&ch, last + 500001u, &r);
  CHECK(r.speed_ckmh == 0u);
  CHECK(r.freq_dhz == 0u);
  CHECK(ch.count == 0u);                          /* history cleared */
}

/* After a stop, a stale timestamp must not look recent once the counter
 * wraps all the way round. */
static void test_stale_after_wrap(void)
{
  ws_params_t p = default_params();
  ws_channel_t ch;
  ws_result_t r;
  ws_init(&ch, &p);
  uint32_t last = feed_edges(&ch, 1000u, period_us_for(&p, 30.0), 10);
  ws_update(&ch, last + 600000u, &r);             /* times out, clears */
  CHECK(r.speed_ckmh == 0u);
  ws_update(&ch, last + 100u, &r);                /* same count 71.6 min later */
  CHECK(r.speed_ckmh == 0u);
}

/* At low speed the window holds less than one period: use one period. */
static void test_low_speed_uses_one_period(void)
{
  ws_params_t p = default_params();
  ws_channel_t ch;
  ws_result_t r;
  ws_init(&ch, &p);
  double period = period_us_for(&p, 3.0);         /* ~56550 us, > 20 ms window */
  uint32_t last = feed_edges(&ch, 0u, period, 3);
  ws_update(&ch, last + 10u, &r);
  CHECK_NEAR(r.speed_ckmh, 300, 2);
}

/* A noise edge right after a real one is dropped and flagged, and the
 * speed is unaffected. */
static void test_glitch_rejected(void)
{
  ws_params_t p = default_params();
  ws_channel_t ch;
  ws_result_t r;
  ws_init(&ch, &p);
  double period = period_us_for(&p, 60.0);
  uint32_t last = feed_edges(&ch, 1000u, period, 10);
  ws_update(&ch, last + 10u, &r);
  CHECK(!r.glitch);
  uint16_t edges_before = ch.edge_count;

  ws_on_edge(&ch, last + 40u);                    /* chatter, 40 us later */
  CHECK(ch.glitch_count == 1u);
  CHECK(ch.edge_count == edges_before);

  /* the next real edges still measure full periods */
  for (int k = 1; k <= 5; k++)
  {
    ws_on_edge(&ch, last + (uint32_t)(k * period + 0.5));
  }
  last = last + (uint32_t)(5 * period + 0.5);
  ws_update(&ch, last + 10u, &r);
  CHECK(r.glitch);
  CHECK_NEAR(r.speed_ckmh, 6000, 15);

  ws_update(&ch, last + 20u, &r);
  CHECK(!r.glitch);                               /* flag clears after reporting */
}

/* Accelerating: the reading follows the newest periods inside the window. */
static void test_acceleration_tracks(void)
{
  ws_params_t p = default_params();
  ws_channel_t ch;
  ws_result_t r;
  ws_init(&ch, &p);
  uint32_t t = feed_edges(&ch, 0u, period_us_for(&p, 40.0), 10);
  double fast = period_us_for(&p, 80.0);
  for (int k = 1; k <= 12; k++)
  {
    t += (uint32_t)(fast + 0.5);
    ws_on_edge(&ch, t);
  }
  ws_update(&ch, t + 10u, &r);
  CHECK_NEAR(r.speed_ckmh, 8000, 25);
}

static void test_saturation(void)
{
  ws_params_t p = default_params();
  p.max_speed_kmh = 2000u;                        /* let absurd edges through */
  ws_channel_t ch;
  ws_result_t r;
  ws_init(&ch, &p);
  uint32_t last = feed_edges(&ch, 0u, period_us_for(&p, 900.0), 10);
  ws_update(&ch, last + 1u, &r);
  CHECK(r.speed_ckmh == 0xFFFFu);
}

static void test_suspect(void)
{
  ws_suspect_t s;
  memset(&s, 0, sizeof s);
  uint16_t sp[2] = { 0u, 3000u };                 /* front 0, rear 30 km/h */
  uint8_t mask = 0u;

  for (int i = 0; i < 299; i++) { mask = ws_suspect_update(&s, sp, 10u, 2000u, 3000u); }
  CHECK(mask == 0u);                              /* 2.99 s: not yet */
  mask = ws_suspect_update(&s, sp, 10u, 2000u, 3000u);
  CHECK(mask == 0x01u);                           /* 3.00 s: front suspect */

  sp[0] = 2950u;                                  /* front comes back */
  mask = ws_suspect_update(&s, sp, 10u, 2000u, 3000u);
  CHECK(mask == 0u);

  sp[0] = 0u; sp[1] = 1500u;                      /* rear below threshold */
  for (int i = 0; i < 500; i++) { mask = ws_suspect_update(&s, sp, 10u, 2000u, 3000u); }
  CHECK(mask == 0u);                              /* both slow: nothing flagged */
}

static void test_can_packing(void)
{
  uint8_t d[8];
  msg_wheel_speed_t m = {
    .front_ckmh = 0x1234u, .rear_ckmh = 0xABCDu,
    .status = WS_STATUS_REAR_GLITCH | WS_STATUS_UNCALIBRATED, .counter = 0x7Fu,
  };
  memset(d, 0xEE, sizeof d);
  can_pack_wheel_speed(&m, d);
  const uint8_t expect[8] = { 0x34, 0x12, 0xCD, 0xAB, 0x28, 0x00, 0x00, 0x7F };
  CHECK(memcmp(d, expect, 8) == 0);

  msg_wheel_speed_diag_t g = {
    .s1_freq_dhz = 3537u, .s2_freq_dhz = 1u, .s1_edges = 0xFFFFu, .s2_edges = 0x0100u,
  };
  can_pack_wheel_speed_diag(&g, d);
  const uint8_t expect_d[8] = { 0xD1, 0x0D, 0x01, 0x00, 0xFF, 0xFF, 0x00, 0x01 };
  CHECK(memcmp(d, expect_d, 8) == 0);
}

int main(void)
{
  struct { const char *name; void (*fn)(void); } tests[] = {
    { "min_period", test_min_period },
    { "no_edges_reads_zero", test_no_edges_reads_zero },
    { "constant_speeds", test_constant_speeds },
    { "timer_wraparound", test_timer_wraparound },
    { "decay_then_stop", test_decay_then_stop },
    { "stale_after_wrap", test_stale_after_wrap },
    { "low_speed_uses_one_period", test_low_speed_uses_one_period },
    { "glitch_rejected", test_glitch_rejected },
    { "acceleration_tracks", test_acceleration_tracks },
    { "saturation", test_saturation },
    { "suspect", test_suspect },
    { "can_packing", test_can_packing },
  };

  for (size_t i = 0; i < sizeof tests / sizeof tests[0]; i++)
  {
    int before = g_failures;
    tests[i].fn();
    printf("%s %s\n", (g_failures == before) ? "ok  " : "FAIL", tests[i].name);
  }
  printf("\n%d checks, %d failed\n", g_checks, g_failures);
  return (g_failures == 0) ? EXIT_SUCCESS : EXIT_FAILURE;
}
