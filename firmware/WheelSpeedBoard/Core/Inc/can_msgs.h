/**
 * @file    can_msgs.h
 * @brief   Byte layout of the frames this board sends. See docs/can-messages.md.
 *
 * All multi-byte fields are little-endian (Intel), matching how the team's
 * CAN-Sim parser reads its own boards' frames.
 */
#ifndef CAN_MSGS_H
#define CAN_MSGS_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* WHEEL_SPEED status byte (byte 4) */
#define WS_STATUS_FRONT_SUSPECT   (1u << 0)  /* front reads 0 while rear is moving */
#define WS_STATUS_REAR_SUSPECT    (1u << 1)  /* rear reads 0 while front is moving */
#define WS_STATUS_FRONT_GLITCH    (1u << 2)  /* front edge(s) rejected as noise this period */
#define WS_STATUS_REAR_GLITCH     (1u << 3)  /* rear edge(s) rejected as noise this period */
#define WS_STATUS_CAN_RECOVERED   (1u << 4)  /* a bus-off recovery has happened since boot */
#define WS_STATUS_UNCALIBRATED    (1u << 5)  /* wheel/ring parameters are placeholders */

typedef struct
{
  uint16_t front_ckmh;  /* 0.01 km/h */
  uint16_t rear_ckmh;   /* 0.01 km/h */
  uint8_t  status;      /* WS_STATUS_* bits */
  uint8_t  counter;     /* increments every frame, wraps at 255 */
} msg_wheel_speed_t;

typedef struct
{
  uint16_t s1_freq_dhz;  /* sensor 1 (J2) edge frequency, 0.1 Hz */
  uint16_t s2_freq_dhz;  /* sensor 2 (J3) edge frequency, 0.1 Hz */
  uint16_t s1_edges;     /* sensor 1 accepted edges since boot, wraps */
  uint16_t s2_edges;     /* sensor 2 accepted edges since boot, wraps */
} msg_wheel_speed_diag_t;

void can_pack_wheel_speed(const msg_wheel_speed_t *m, uint8_t out[8]);
void can_pack_wheel_speed_diag(const msg_wheel_speed_diag_t *m, uint8_t out[8]);

#ifdef __cplusplus
}
#endif

#endif /* CAN_MSGS_H */
