/**
 * @file    can_msgs.c
 * @brief   Packs the frames this board sends. See docs/can-messages.md.
 */
#include "can_msgs.h"

static void put_u16_le(uint8_t *dst, uint16_t v)
{
  dst[0] = (uint8_t)(v & 0xFFu);
  dst[1] = (uint8_t)(v >> 8);
}

void can_pack_wheel_speed(const msg_wheel_speed_t *m, uint8_t out[8])
{
  put_u16_le(&out[0], m->front_ckmh);
  put_u16_le(&out[2], m->rear_ckmh);
  out[4] = m->status;
  out[5] = 0u;  /* reserved */
  out[6] = 0u;  /* reserved */
  out[7] = m->counter;
}

void can_pack_wheel_speed_diag(const msg_wheel_speed_diag_t *m, uint8_t out[8])
{
  put_u16_le(&out[0], m->s1_freq_dhz);
  put_u16_le(&out[2], m->s2_freq_dhz);
  put_u16_le(&out[4], m->s1_edges);
  put_u16_le(&out[6], m->s2_edges);
}
