---
title: Robot serial protocol
description: Clock sync, pose feedback, and external-pose modes.
group: Developer guide
order: 7
---

# Robot serial protocol

## Transport

`RobotLink` uses a discovered port at 115200 baud, 8N1, without flow control. `SerialPort` abstracts Windows COM and POSIX tty operations. Frames contain magic bytes `47 56`, a big-endian length, a MessagePack array and a CRC-32 checksum.

```text
[0, sequence, t0]
[1, sequence, t0, t1, t2]
[2, timestamp, x, y, yaw, averageTagDistance, rawX, rawY, rawYaw]
[3, timestamp, x, y, yaw, forwardVelocity, leftVelocity, angularVelocity]
[4, mode]
```

## Clock and feedback

GoatVision synchronizes clocks using round-trip time and converts capture timestamps to robot time. The robot returns its filtered pose and robot-relative velocities.
Vision messages include both the filtered planar pose and the raw planar pose from the same contributing camera and frame.

`INTERNAL_ONLY` ignores feedback; `FILTERED` fuses it; `EXTERNAL_ONLY` anchors pose and replays later motion. Distance-heading trig requires recent feedback. Pose messages are sent only when the contributing camera’s latest frame still contains tags.

## Time and stale feedback

GoatVision uses its own steady clock for tracking. Robot timestamps are converted using the synchronized offset; they are not wall-clock time. The robot should send feedback frequently. GoatVision rejects samples more than 250 ms old or 50 ms in the future after conversion and rejects out-of-order feedback.

## Coordinate and mode details

Field coordinates are north-west-up: X forward, Y left, yaw counterclockwise. Velocities are robot-relative forward/left and angular velocity is counterclockwise. The robot can change mode independently of pose updates; the mode persists for that connection.

The feedback may already include previous vision observations, so it is correlated with GoatVision measurements. High-trust filtering is not independent sensor fusion. Validate on the actual robot before relying on it.
