---
title: Calibration and 3D detection
description: Configure intrinsics, mounting, and AprilTag pose behavior.
group: Using GoatVision
order: 2
---

# Calibration and 3D detection

## Camera calibration

Add Calibration opens a per-camera dialog. Enter `fx`, `fy`, `cx`, `cy` and eight OpenCV distortion coefficients: `k1`, `k2`, `p1`, `p2`, `k3`, `k4`, `k5`, `k6`. The selected capture resolution is saved as the reference; intrinsics scale when capture resolution changes.

## Detection controls

- Decimate reduces processing resolution; blur smooths input; threads controls detector concurrency.
- Decision margin filters weak detections; refine edges improves corner localization.
- Tag IDs accepts comma-separated values from 0 to 255. Empty means all IDs.
- 3D AprilTag mode is disabled until calibration exists.

## Single-tag strategies

These strategies decide how to turn a tag observation into a robot pose. The detector supplies a best and an alternate transform, reprojection errors and ambiguity. A low ambiguity score indicates a clearer solution; it does not guarantee that the robot pose is accurate. The shared tracker can prefer a temporally coherent solution when ambiguity is high and a reliable prior pose exists.

### Lowest ambiguity

Selects the tag with the lowest ambiguity score and uses its best transform. It is a simple, useful fallback when the robot starts with no reliable heading or prior pose, and it is the fallback when Distance-heading trig has no recent robot feedback.

**Pros:** no external IMU is required; it is predictable and avoids averaging unrelated observations. **Cons:** it uses the full estimated tag orientation, which can be unstable at distance, and it does not use a prior pose to resolve a flip. Use it for initial acquisition or diagnosis, not as the default when accurate alignment matters.

### Closest to floor

Compares candidate robot poses and selects the one whose height is closest to zero. It can consider alternate transforms and field discriminators when they are unresolved.

**Pros:** useful when the robot is on a flat field and no reliable prior pose exists. **Cons:** the result depends on correct camera mounting and tag geometry; an incorrect camera height or tilt can bias the choice. It is not the same as **Snap robot pose to floor**, which changes the displayed filtered output rather than choosing the estimate.

### Closest to previous pose

Chooses the candidate whose translation is closest to the tracked reference pose. The implementation compares position, not heading, and can consider the alternate transform when ambiguity remains unresolved.

**Pros:** helps maintain temporal continuity and avoid sudden branch switches when the prior pose is good. **Cons:** a stale or incorrect seed can keep the estimate on the wrong branch, and a large real movement can make the prior less useful. Use it when the robot’s recent pose is trustworthy.

### Ambiguity-weighted average

Combines valid tag-derived robot translations and rotations, weighting each by inverse ambiguity. Lower-ambiguity tags contribute more; a single tag is effectively unchanged. When multiple tags are visible, the normal pipeline prefers PnP unless **Always use single-tag estimation** is enabled.

**Pros:** can combine several agreeing observations. **Cons:** a near-zero ambiguity can dominate the weighting, and averaging conflicting or incorrectly identified tags can hide the disagreement. Use it when multiple independent tags agree and you explicitly want this strategy rather than PnP.

### Distance-heading trig

Uses the nearest tag’s estimated distance and its observed image angle, together with the robot-provided heading and camera mounting transform. It does **not** use the unstable tag-derived robot orientation as the final heading; it uses the heading supplied by the robot.

**Pros:** usually the most stable and accurate choice for aligning to a target or goal. VEX AprilTags are small—18 cm—and at typical distances the full pose estimate can be inaccurate even with GoatVision’s filtering. The tag’s position/distance is generally more stable than its orientation, so this strategy uses the more reliable distance and bearing while taking heading from the robot.

**Cons:** it requires recent robot feedback; without it, GoatVision falls back to lowest ambiguity. It also cannot correct for IMU heading drift because it directly uses the robot-provided heading. A biased heading, incorrect mounting transform, wrong field discriminator, or poor tag bearing will still bias the result. Use it when the robot’s heading source is trustworthy and you care about alignment to a target or goal.

### Choosing a strategy

For normal alignment to a field target, start with **Distance-heading trig** if recent robot heading is available. Use **Closest to previous pose** when continuity matters and the seed is reliable; use **Lowest ambiguity** when starting without a reliable seed; use **Closest to floor** when the mounting and flat-field assumptions are sound. Use **Ambiguity-weighted average** only when you understand which tags contribute and they agree.

## Mounting

Robot-to-camera X, Y and Z are meters; yaw, pitch and roll are degrees. This transform describes the camera relative to the robot, not the field. Snap to floor affects the filtered display only; the raw estimate remains unsnapped.

## How to enter calibration

Use values from a calibration performed at the selected capture resolution. Enter all eight distortion coefficients, including zeros for unused terms. Save, then enable 3D mode. If you change capture resolution, the saved intrinsics scale from the reference resolution; distortion coefficients remain unchanged.

![Calibration dialog with intrinsics, distortion coefficients and Save/Cancel controls labeled](./images/calibration-dialog.png)

## Checking the result

Place a known tag in view and compare the robot pose with the physical setup. If the pose is consistently offset, verify mounting translation first. If it is rotated, verify yaw, pitch and roll. If it changes with distance or camera position, revisit intrinsics and distortion rather than treating it as a filter problem.

## Ambiguity and multiple tags

Single-tag estimates can be ambiguous, especially at oblique angles. The tracker prefers the lower-error solution unless ambiguity is high and a temporal seed is available. Multiple tags can improve confidence, but only when their field identities and mounting geometry agree. If the field has repeated IDs, use the discriminator and a reliable robot pose seed to disambiguate.
