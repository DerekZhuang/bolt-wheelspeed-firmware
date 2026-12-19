# can messages

classic can, 500k, 11 bit ids, 8 bytes, little endian (intel) like the other team boards. board only transmits, rejects everything coming in

dbc w/ both messages: [wheel_speed.dbc](wheel_speed.dbc) (logger, busmaster/pcan-view, cantools)

**ids are placeholders.** 0x710/0x711 arent in the cheat sheet yet. put them next to the other team boards (gpcm 0x700, pdu 0x701-0x706), clear of everything CAN-Sim knows about. once real ones are assigned change `CAN_ID_WHEEL_SPEED` / `CAN_ID_WHEEL_SPEED_DIAG` in app_config.h + the dbc

## 0x710 WHEEL_SPEED (10ms)

| byte | field | type | scale | notes |
|---|---|---|---|---|
| 0-1 | front speed | uint16 | 0.01 km/h | 0 when stopped, saturates 655.35 |
| 2-3 | rear speed | uint16 | 0.01 km/h | same |
| 4 | status | bits | | below |
| 5 | reserved | | | 0 |
| 6 | reserved | | | 0 |
| 7 | counter | uint8 | | +1 every frame, wraps |

status byte

| bit | name | meaning |
|---|---|---|
| 0 | FRONT_SUSPECT | front 0 while rear >20 km/h for 3s |
| 1 | REAR_SUSPECT | rear 0 while front >20 km/h for 3s |
| 2 | FRONT_GLITCH | front edge(s) dropped as noise since last frame |
| 3 | REAR_GLITCH | rear edge(s) dropped as noise since last frame |
| 4 | CAN_RECOVERED | came back from bus-off at least once since power up |
| 5 | UNCALIBRATED | circumference or slot count still a placeholder |
| 6-7 | reserved | 0 |

suspect = hint not a fault. wheelie or locked wheel under braking looks the same so speed still goes out as measured. broken sensor wire also just reads 0 (pullup holds it high), this bit is the only way the board can point at that

ex: `34 12 CD AB 28 00 00 7F` = front 46.60, rear 439.81, REAR_GLITCH + UNCALIBRATED, counter 127

## 0x711 WHEEL_SPEED_DIAG (100ms)

raw numbers, no wheel params needed. for bench testing the ring

| byte | field | type | scale | notes |
|---|---|---|---|---|
| 0-1 | sensor 1 (J2) freq | uint16 | 0.1 hz | edges/s |
| 2-3 | sensor 2 (J3) freq | uint16 | 0.1 hz | |
| 4-5 | sensor 1 edge count | uint16 | | good edges since power up, wraps |
| 6-7 | sensor 2 edge count | uint16 | | |

## who uses it

- dash: show speed, prob rear (or front since rear spins up under wheelspin). UNCALIBRATED = dont display
- VCU / traction control: slip = (rear - front) / front. ignore slip if either SUSPECT bit is set or the counter stops changing
- logger: log both. diag frame is cheap and helps figure out a bad ring / air gap after the fact
