#include "math/geometry/Pose3d.h"
#include "pipeline/PoseOutput.h"

#include <cmath>
#include <iostream>

using namespace units::literals;

bool samePose(const Pose3d &actual, const Pose3d &expected)
{
    return (actual.getTranslation().getVector() - expected.getTranslation().getVector()).norm() < 1e-9 &&
           actual.getRotation().getQuaternion().angularDistance(
               expected.getRotation().getQuaternion()) < 1e-9;
}

int main()
{
    const Pose3d robot(1.0_m, -0.5_m, 0.2_m, Rotation3d(0.2_rad, -0.1_rad, 0.7_rad));
    const Pose3d tag(-0.4_m, 1.2_m, 0.8_m, Rotation3d(-0.3_rad, 0.2_rad, -1.0_rad));
    const Transform3d mounts[] = {
        Transform3d(),
        Transform3d(Translation3d(0.2_m, -0.1_m, 0.3_m), Rotation3d(0_rad, 0_rad, 1.0_rad)),
        Transform3d(Translation3d(-0.2_m, 0.4_m, 0.1_m), Rotation3d(0.4_rad, -0.3_rad, 0.8_rad)),
    };

    for (const auto &mount : mounts)
    {
        Pose3d camera = robot;
        camera += mount;
        const Transform3d cameraToTag(camera, tag);
        const Transform3d tagToRobot = -cameraToTag - mount;
        Pose3d estimatedRobot = tag;
        estimatedRobot += tagToRobot;
        if (!samePose(estimatedRobot, robot))
        {
            std::cerr << "Robot field pose did not recover the original robot pose\n";
            return 1;
        }

        Pose3d recoveredCamera = estimatedRobot;
        recoveredCamera += mount;
        if (!samePose(recoveredCamera, camera))
        {
            std::cerr << "Camera field pose did not recover the original camera pose\n";
            return 1;
        }
    }

    const Pose3d tilted(0.6_m, -0.3_m, 0.5_m, Rotation3d(0.3_rad, -0.2_rad, -0.7_rad));
    const Pose3d flat(0.6_m, -0.3_m, 0_m, Rotation3d(0_rad, 0_rad, -0.7_rad));
    if (!samePose(robotPoseForOutput(tilted, false), tilted) ||
        !samePose(robotPoseForOutput(tilted, true), flat))
    {
        std::cerr << "Floor snapping must preserve X, Y, and heading only\n";
        return 1;
    }
}
