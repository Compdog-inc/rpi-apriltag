---
title: Pose and geometry classes
description: Tag matching, filtering, and coordinate systems.
group: Developer guide
order: 5
---

# Pose and geometry classes

## AprilTag estimation

`ApriltagFieldLayout` stores field tags and corners. `ApriltagPoseEstimate` stores best/alternate transforms, reprojection errors and ambiguity. `ApriltagPoseEstimator::estimateTagPoses` solves tag transforms; `estimatePnp` uses multiple tags. Single-tag methods include lowest ambiguity, closest to floor/pose, average and Distance-heading trig.

`tryAssignTagDiscriminators` is a legacy helper; the shared tracker uses `PoseObservationMatcher` for temporal matching.

## Shared tracking

`RobotPoseTracker::update` matches observations and filters accepted raw estimates. `setRobotPose` accepts timestamped external pose and robot-relative velocity. `PoseObservationMatcher` associates tags across frames and enforces discriminator identity; `PoseCandidates` generates field matches.

`PoseKalmanFilter` replays delayed samples and supports `INTERNAL_ONLY`, `FILTERED` and `EXTERNAL_ONLY`. `AdaptivePoseAxis` mixes quiet and maneuvering hypotheses.

## Geometry and uncertainty

`Pose2d`/`Pose3d`, `Translation2d`/`3d`, `Rotation2d`/`3d`, `Transform2d`/`3d` and `Twist2d`/`3d` provide coordinate operations and interpolation.

`PoseMath` converts components and wraps angles. `PoseMeasurementNoise` estimates covariance from corner geometry and ambiguity; when the geometry cannot produce a usable Jacobian, it falls back to tag distance and image scale instead of discarding the frame. Invalid corner coordinates still reject the measurement. `PoseNoiseLimits` bounds uncertainty. `TimeInterpolatableBuffer` stores timestamped samples and interpolates between them.

## Measurement lifecycle

`RobotPoseTracker::update` receives each camera’s detection update. It matches tag identities, selects a pose strategy, estimates uncertainty and updates the shared filter. A frame with no tags or a rejected measurement publishes no raw or filtered robot pose for that camera and cannot send a pending measurement from it. `clearCamera` removes pending output for a camera that lost visibility; `takeMeasurement` returns only a recent accepted measurement for robot transmission.

`setRobotMode` changes how external feedback is interpreted. `setRobotPose` converts robot-relative velocities to field coordinates and inserts a timestamped update; `reset` clears tracking state. Keep external feedback and raw vision distinct so debugging can show which source caused a jump.

## Filtering and matching

`PoseKalmanFilter::update` accepts vision samples; `updateExternal` inserts external samples; `poseAt` interpolates or predicts. `AdaptivePoseAxis` initializes, predicts and corrects each axis and blends quiet/maneuver hypotheses. Sparse frames allow a wider innovation gate, while velocity is damped between slow observations and the position correction cannot overshoot a measurement. Around 10 FPS, consecutive movement in the same direction boosts the maneuver hypothesis so the filter follows motion promptly; a stop brakes that hypothesis instead of extrapolating the previous velocity.

`PoseObservationMatcher::match` builds candidate associations and `commit` stores accepted associations. `MinimumCostAssignment` resolves competing identities. When changing this logic, test repeated IDs, delayed camera samples and one-tag ambiguity explicitly.

Nearby faces with the same tag ID are treated as one physical goal for matching. The matcher uses the seed camera position to rule out back-facing tags when choosing between discriminators, and the observed image bearing plus tag distance to compare nearby faces without letting a noisy tag orientation rotate the robot around the goal. It prefers the previous face while both remain visible, but releases that preference when the old face becomes edge-on and another is clearly visible. This field-facing check is not applied to IPPE hypotheses after a face is known.

Within the selected face, IPPE best/alternate hypotheses are compared separately against a robot pose updated within 750 ms. A recent external robot pose can also supply that seed. This resolves left/right flips on the same face without switching the discriminator. The alternate is used only when it is clearly closer and its perspective is plausible; a heading more than 75 degrees from the recent robot heading is rejected. At distances of 0.5 m and above, the matcher considers ambiguity ratios from 0.7; closer observations retain the stricter 0.8 threshold. Without a recent robot pose it keeps the best hypothesis rather than guessing from stale history.

For a stationary camera, the matcher also remembers the last accepted camera-to-tag transform. If the two hypotheses swap between adjacent frames but their absolute reprojection errors remain comparable, it preserves the transform closest to the preceding frame even when the best/alternate error ratio is low. This continuity is separate from discriminator matching and is released when the recent robot pose indicates genuine movement.
