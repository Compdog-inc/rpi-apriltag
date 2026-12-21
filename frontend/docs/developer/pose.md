---
title: Pose and geometry classes
description: Tag matching, filtering, and coordinate systems.
group: Developer guide
order: 5
---

# Pose and geometry classes

## AprilTag estimation

`ApriltagFieldLayout` stores field tags and corners. `ApriltagPoseEstimate` stores best/alternate transforms, reprojection errors and ambiguity. `ApriltagPoseEstimator::estimateTagPoses` solves tag transforms; `estimatePnp` uses multiple tags. Single-tag methods include lowest ambiguity, closest to floor/pose, average and distance + heading.

`tryAssignTagDiscriminators` is a legacy helper; the shared tracker uses `PoseObservationMatcher` for temporal matching.

## Shared tracking

`RobotPoseTracker::update` matches observations and filters accepted raw estimates. `setRobotPose` accepts timestamped external pose and robot-relative velocity. `PoseObservationMatcher` associates tags across frames and enforces discriminator identity; `PoseCandidates` generates field matches.

`PoseKalmanFilter` replays delayed samples and supports `INTERNAL_ONLY`, `FILTERED` and `EXTERNAL_ONLY`. `AdaptivePoseAxis` mixes quiet and maneuvering hypotheses.

## Geometry and uncertainty

`Pose2d`/`Pose3d`, `Translation2d`/`3d`, `Rotation2d`/`3d`, `Transform2d`/`3d` and `Twist2d`/`3d` provide coordinate operations and interpolation.

`PoseMath` converts components and wraps angles. `PoseMeasurementNoise` estimates covariance from corner geometry and ambiguity; `PoseNoiseLimits` bounds uncertainty. `TimeInterpolatableBuffer` stores timestamped samples and interpolates between them.

## Measurement lifecycle

`RobotPoseTracker::update` receives each camera’s detection update. It matches tag identities, selects a pose strategy, estimates uncertainty and updates the shared filter. `clearCamera` removes pending output for a camera that lost visibility; `takeMeasurement` returns only a recent accepted measurement for robot transmission.

`setRobotMode` changes how external feedback is interpreted. `setRobotPose` converts robot-relative velocities to field coordinates and inserts a timestamped update; `reset` clears tracking state. Keep external feedback and raw vision distinct so debugging can show which source caused a jump.

## Filtering and matching

`PoseKalmanFilter::update` accepts vision samples; `updateExternal` inserts external samples; `poseAt` interpolates or predicts. `AdaptivePoseAxis` initializes, predicts and corrects each axis and blends quiet/maneuver hypotheses.

`PoseObservationMatcher::match` builds candidate associations and `commit` stores accepted associations. `MinimumCostAssignment` resolves competing identities. When changing this logic, test repeated IDs, delayed camera samples and one-tag ambiguity explicitly.
