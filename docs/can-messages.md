# CAN messages

Classic CAN, 500 kbit/s, 11-bit IDs, 8 data bytes, little-endian (Intel) like the team's other boards. The board only transmits. It rejects every incoming frame.

A DBC with both messages is in [`wheel_speed.dbc`](wheel_speed.dbc), for the logger, BusMaster/PCAN-View, or `cantools`.

> **The IDs are placeholders.** 0x710 and 0x711 are not in the team CAN cheat sheet yet. They sit next to the other team-built boards (GPCM 0x700, PDU 0x701 to 0x706) and are clear of every ID CAN-Sim knows about. Get them assigned, then change `CAN_ID_WHEEL_SPEED` and `CAN_ID_WHEEL_SPEED_DIAG` in `app_config.h` and the DBC.

## 0x710 WHEEL_SPEED (every 10 ms)

| Byte | Field | Type | Scale | Notes |
|---|---|---|---|---|
| 0 to 1 | Front speed | uint16 | 0.01 km/h | 0 when stopped, saturates at 655.35 |
| 2 to 3 | Rear speed | uint16 | 0.01 km/h | same |
| 4 | Status | bit field | | see below |
| 5 | reserved | | | 0 |
| 6 | reserved | | | 0 |
| 7 | Counter | uint8 | | +1 every frame, wraps 255 to 0 |

Status byte:

| Bit | Name | Meaning |
|---|---|---|
| 0 | FRONT_SUSPECT | Front reads 0 while rear has been above 20 km/h for 3 s |
| 1 | REAR_SUSPECT | Rear reads 0 while front has been above 20 km/h for 3 s |
| 2 | FRONT_GLITCH | Front edge(s) rejected as noise since the last frame |
| 3 | REAR_GLITCH | Rear edge(s) rejected as noise since the last frame |
| 4 | CAN_RECOVERED | The board has come back from bus-off at least once since power-up |
| 5 | UNCALIBRATED | Wheel circumference or ring slot count is still a placeholder |
| 6 to 7 | reserved | 0 |

SUSPECT is a hint, not a fault. A wheelie or a locked wheel under braking looks the same, so the speed is still sent as measured. A sensor with a broken wire also just reads 0 (the pull-up holds the line high), and this bit is the only way the board can point at it.

Example: `34 12 CD AB 28 00 00 7F` is front 46.60 km/h, rear 439.81 km/h, REAR_GLITCH and UNCALIBRATED set, counter 127.

## 0x711 WHEEL_SPEED_DIAG (every 100 ms)

Raw numbers that need no wheel parameters, for bench testing the target ring.

| Byte | Field | Type | Scale | Notes |
|---|---|---|---|---|
| 0 to 1 | Sensor 1 (J2) frequency | uint16 | 0.1 Hz | edges per second |
| 2 to 3 | Sensor 2 (J3) frequency | uint16 | 0.1 Hz | |
| 4 to 5 | Sensor 1 edge count | uint16 | | accepted edges since power-up, wraps |
| 6 to 7 | Sensor 2 edge count | uint16 | | |

## Consumers

- **Dash:** show speed, likely from the rear wheel (or front, since the rear spins up under wheelspin). Treat UNCALIBRATED as "do not display".
- **VCU (traction control):** slip = (rear - front) / front. Ignore slip when either SUSPECT bit is set or the counter stops changing.
- **Logger:** log both frames. The DIAG frame is cheap and helps diagnose a bad ring or air gap after the fact.
