# Robot serial protocol, version 1

This protocol is between GoatVision and the robot. It is independent of the
frontend WebSocket protocol. There is no version negotiation; both ends must
implement this version.

## Transport and framing

Select a discovered serial device in Settings (a Linux device or a Windows
COM port). The saved selection remains available when the device is unplugged;
GoatVision retries it automatically. Both platforms use **115200 baud, 8 data
bits, no parity, 1 stop bit**, with no hardware or software flow control.

Each frame consists of:

1. Two magic bytes: `47 56` (hex).
2. Payload length as an unsigned 16-bit big-endian integer, from 1 to 1024.
3. One complete MessagePack value: an array. All nested values in these
   messages are scalars; do not send maps or string keys.
4. CRC-32/ISO-HDLC of the payload only, as an unsigned 32-bit big-endian
   integer (polynomial `0x04C11DB7`, reflected polynomial `0xEDB88320`,
   initial value `0xFFFFFFFF`, reflected input/output, final XOR
   `0xFFFFFFFF`).

Serial reads and writes can split or combine frames arbitrarily. Receivers
must buffer partial frames, reject invalid lengths, CRCs, types, and values,
and resynchronize on the magic bytes.

## Clocks and synchronization

Timestamps are signed 64-bit-compatible, nonnegative **integer microseconds**
on each device's monotonic clock, not wall-clock or Unix time. Numeric pose
and velocity fields are finite MessagePack numbers. GoatVision performs all
tracking and filtering in its own monotonic clock.

GoatVision sends a sync request approximately once per second:

```
[0, sequence, t0]
```

`sequence` is a nonnegative integer and `t0` is GoatVision's send time.
The robot immediately returns:

```
[1, sequence, t0, t1, t2]
```

Echo `sequence` and `t0` unchanged. `t1` is the robot time on receipt and
`t2` is the robot time immediately before sending the response. On receipt
at GoatVision time `t3`, the estimated robot-minus-GoatVision offset is
`((t1 - t0) + (t2 - t3)) / 2`; the round-trip network time is
`(t3 - t0) - (t2 - t1)`. GoatVision accepts only the current request with
a round trip from 0 to 200 ms. It considers the robot disconnected if no
valid sync has arrived for three seconds. A serial disconnect or a clock
offset jump greater than 0.5 seconds clears external-pose mode and feedback;
the robot must send its mode again. Send sync responses promptly to minimize
timestamp error. Asymmetric serial latency cannot be measured by this exchange.

## Vision pose: GoatVision to robot

```
[2, timestamp, x, y, yaw, averageTagDistance, rawX, rawY, rawYaw]
```

The timestamp is the contributing camera frame's capture time converted to
robot time. Position and average tag distance are meters; yaw is in radians.
The field frame is north-west-up: x forward, y left and yaw counterclockwise
about the upward z axis. `averageTagDistance` is the
mean camera-to-tag distance of the tags used in that estimate. GoatVision
sends the latest accepted filtered measurement only if its camera's latest
frame still contains the contributing tags, and only while clocks are
synchronized. Old camera frames and pending measurements are discarded.
`rawX`, `rawY`, and `rawYaw` are the unfiltered planar pose from the same
contributing camera and capture frame, in the same field coordinate system.

## External pose mode: robot to GoatVision

```
[4, mode]
```

## Replay recording: robot to GoatVision

```
[5, seconds]
```

`seconds` is a positive finite number, up to 3600. GoatVision saves the
available trailing interval for every active camera. The recording can be
requested without changing external pose mode. Replay files are stored in
the `replay` folder next to the settings.

The robot may send this at any time after synchronization and need only resend
it when changing modes or after reconnection. Mode persists for that connection:

| Value | Mode | Meaning |
|---|---|---|
| 0 | `INTERNAL_ONLY` | Default after connect or sync loss. Ignore external pose and velocity. |
| 1 | `FILTERED` | Fuse the external pose and velocity at their timestamp with very high trust, then replay later observations. |
| 2 | `EXTERNAL_ONLY` | Replace planar pose and velocity at their timestamp, preserving subsequent motion through replay. |

This selects how feedback influences GoatVision's internal tracker; it does not
disable vision measurements to the robot. Changes are not retroactive to
previously accepted external updates.

## External pose and velocity: robot to GoatVision

```
[3, timestamp, x, y, yaw, forwardVelocity, leftVelocity, angularVelocity]
```

The timestamp is the robot monotonic time at which the state was estimated,
not the send time. `x` and `y` are field-frame meters, `yaw` is field-frame
radians, linear velocities are **robot-relative** meters per second (forward
and left), and angular velocity is counterclockwise radians per second.
GoatVision converts velocity to the field frame using the supplied yaw. The
robot should send updates frequently; GoatVision rejects samples more than
250 ms old or more than 50 ms in the future after clock conversion, as well
as out-of-order feedback. The distance-and-heading single-tag method requires
a recent accepted robot pose in `FILTERED` or `EXTERNAL_ONLY` mode; otherwise
GoatVision uses lowest ambiguity.

The external feedback includes the robot's own filtered state, potentially
already influenced by previous vision observations. It is therefore correlated
with GoatVision's measurements; the high-trust filter is not a statistically
independent sensor fusion. Validate the system and its uncertainty on the
actual robot before relying on it.
