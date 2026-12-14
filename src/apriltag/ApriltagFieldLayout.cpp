#include "apriltag/ApriltagFieldLayout.h"

#include "math/util/MathUtils.h"

using namespace units::length;
using namespace units::literals;

std::optional<Pose3d> ApriltagFieldLayout::getTagPose(uint8_t id, uint8_t discriminator) const
{
       for (const auto &position : positions)
       {
              if (position.id == id && position.discriminator == discriminator)
              {
                     return position.pose;
              }
       }
       return std::nullopt;
}

std::vector<Pose3d> ApriltagFieldLayout::getAllTagPoses() const
{
       std::vector<Pose3d> tagPoses;
       tagPoses.reserve(positions.size());
       for (const auto &position : positions)
       {
              tagPoses.push_back(position.pose);
       }
       return tagPoses;
}

meter_t ApriltagFieldLayout::getTagSize() const
{
       return tagSize;
}

std::array<cv::Point3f, 4> ApriltagFieldLayout::getLocalTagCorners() const
{
       float halfSize = static_cast<float>(tagSize.to<double>() / 2.0);
       return {
           cv::Point3f(-halfSize, halfSize, 0.0f), // Bottom-right
           cv::Point3f(halfSize, halfSize, 0.0f),  // Bottom-left
           cv::Point3f(halfSize, -halfSize, 0.0f), // Top-left
           cv::Point3f(-halfSize, -halfSize, 0.0f) // Top-right
       };
}

std::optional<std::array<cv::Point3f, 4>> ApriltagFieldLayout::getFieldTagCorners(
    uint8_t id, uint8_t discriminator) const
{
       std::optional<Pose3d> tagPoseOpt = getTagPose(id, discriminator);
       if (!tagPoseOpt.has_value())
       {
              return std::nullopt;
       }

       Pose3d tagPose = convertNWUToEDN(tagPoseOpt.value());
       std::array<cv::Point3f, 4> localCorners = getLocalTagCorners();
       std::array<cv::Point3f, 4> fieldCorners;

       for (size_t i = 0; i < localCorners.size(); ++i)
       {
              Transform3d cornerTransform(Translation3d(meter_t(static_cast<double>(localCorners[i].x)),
                                                        meter_t(static_cast<double>(localCorners[i].y)),
                                                        meter_t(static_cast<double>(localCorners[i].z))),
                                          Rotation3d());
              Pose3d cornerPose = tagPose + cornerTransform;
              fieldCorners[i] = cv::Point3f(cornerPose.getX().to<float>(), cornerPose.getY().to<float>(),
                                            cornerPose.getZ().to<float>());
       }

       return fieldCorners;
}

ApriltagFieldLayout ApriltagFieldLayout::create2027OverrideFieldLayout()
{
       std::vector<ApriltagFieldPosition> positions = {
           // Center goal
           ApriltagFieldPosition(0, 1,
                                 Pose3d(-4.86e-8_m, -0.0486358671_m, 0.1780522586_m,
                                        Rotation3d(0_deg, -5_deg, -90_deg))),
           ApriltagFieldPosition(
               0, 2,
               Pose3d(0.0486357679_m, -4.86e-8_m, 0.1780522586_m, Rotation3d(0_deg, -5_deg, 0_deg))),
           ApriltagFieldPosition(
               0, 3,
               Pose3d(-5.06e-8_m, 0.048635768_m, 0.1780522586_m, Rotation3d(0_deg, -5_deg, 90_deg))),
           ApriltagFieldPosition(0, 4,
                                 Pose3d(-0.0486358671_m, -5.06e-8_m, 0.1780522586_m,
                                        Rotation3d(0_deg, -5_deg, 180_deg))),

           // Red side goals
           ApriltagFieldPosition(1, 1,
                                 Pose3d(-1.1961171166_m, 0.5494226669_m, 0.1018522586_m,
                                        Rotation3d(0_deg, -5_deg, -90_deg))),
           ApriltagFieldPosition(
               1, 2,
               Pose3d(-1.1474813_m, 0.5980584854_m, 0.1018522586_m, Rotation3d(0_deg, -5_deg, 0_deg))),
           ApriltagFieldPosition(1, 3,
                                 Pose3d(-1.1961171186_m, 0.646694302_m, 0.1018522586_m,
                                        Rotation3d(0_deg, -5_deg, 90_deg))),
           ApriltagFieldPosition(1, 4,
                                 Pose3d(-1.2447529351_m, 0.5980584834_m, 0.1018522586_m,
                                        Rotation3d(0_deg, -5_deg, 180_deg))),
           ApriltagFieldPosition(2, 1,
                                 Pose3d(-1.1961171166_m, -0.6466944011_m, 0.0378522586_m,
                                        Rotation3d(0_deg, -5_deg, -90_deg))),
           ApriltagFieldPosition(2, 2,
                                 Pose3d(-1.1474813001_m, -0.5980585826_m, 0.0378522586_m,
                                        Rotation3d(0_deg, -5_deg, 0_deg))),
           ApriltagFieldPosition(2, 3,
                                 Pose3d(-1.1961171186_m, -0.549422766_m, 0.0378522586_m,
                                        Rotation3d(0_deg, -5_deg, 90_deg))),
           ApriltagFieldPosition(2, 4,
                                 Pose3d(-1.2447529351_m, -0.5980585846_m, 0.0378522586_m,
                                        Rotation3d(0_deg, -5_deg, 180_deg))),
           ApriltagFieldPosition(3, 1,
                                 Pose3d(-0.5980585826_m, -1.2447529351_m, 0.0378522586_m,
                                        Rotation3d(0_deg, -5_deg, -90_deg))),
           ApriltagFieldPosition(3, 2,
                                 Pose3d(-0.5494227661_m, -1.1961171166_m, 0.0378522586_m,
                                        Rotation3d(0_deg, -5_deg, 0_deg))),
           ApriltagFieldPosition(3, 3,
                                 Pose3d(-0.5980585846_m, -1.1474813_m, 0.0378522586_m,
                                        Rotation3d(0_deg, -5_deg, 90_deg))),
           ApriltagFieldPosition(3, 4,
                                 Pose3d(-0.6466944011_m, -1.1961171186_m, 0.0378522586_m,
                                        Rotation3d(0_deg, -5_deg, 180_deg))),
           ApriltagFieldPosition(4, 1,
                                 Pose3d(0.5980584854_m, -1.2447529351_m, 0.1018522586_m,
                                        Rotation3d(0_deg, -5_deg, -90_deg))),
           ApriltagFieldPosition(4, 2,
                                 Pose3d(0.6466943019_m, -1.1961171166_m, 0.1018522586_m,
                                        Rotation3d(0_deg, -5_deg, 0_deg))),
           ApriltagFieldPosition(4, 3,
                                 Pose3d(0.5980584834_m, -1.1474813_m, 0.1018522586_m,
                                        Rotation3d(0_deg, -5_deg, 90_deg))),
           ApriltagFieldPosition(4, 4,
                                 Pose3d(0.5494226669_m, -1.1961171186_m, 0.1018522586_m,
                                        Rotation3d(0_deg, -5_deg, 180_deg))),

           // Blue side goals
           ApriltagFieldPosition(1, 5,
                                 Pose3d(1.1961170194_m, -0.6466944011_m, 0.1018522586_m,
                                        Rotation3d(0_deg, -5_deg, -90_deg))),
           ApriltagFieldPosition(1, 6,
                                 Pose3d(1.2447528359_m, -0.5980585826_m, 0.1018522586_m,
                                        Rotation3d(0_deg, -5_deg, 0_deg))),
           ApriltagFieldPosition(1, 7,
                                 Pose3d(1.1961170174_m, -0.5494227661_m, 0.1018522586_m,
                                        Rotation3d(0_deg, -5_deg, 90_deg))),
           ApriltagFieldPosition(1, 8,
                                 Pose3d(1.1474812009_m, -0.5980585846_m, 0.1018522586_m,
                                        Rotation3d(0_deg, -5_deg, 180_deg))),
           ApriltagFieldPosition(2, 5,
                                 Pose3d(1.1961170194_m, 0.5494226669_m, 0.0378522586_m,
                                        Rotation3d(0_deg, -5_deg, -90_deg))),
           ApriltagFieldPosition(2, 6,
                                 Pose3d(1.244752836_m, 0.5980584854_m, 0.0378522586_m,
                                        Rotation3d(0_deg, -5_deg, 0_deg))),
           ApriltagFieldPosition(2, 7,
                                 Pose3d(1.1961170174_m, 0.6466943019_m, 0.0378522586_m,
                                        Rotation3d(0_deg, -5_deg, 90_deg))),
           ApriltagFieldPosition(2, 8,
                                 Pose3d(1.1474812009_m, 0.5980584834_m, 0.0378522586_m,
                                        Rotation3d(0_deg, -5_deg, 180_deg))),
           ApriltagFieldPosition(3, 5,
                                 Pose3d(0.5980584854_m, 1.1474812009_m, 0.0378522586_m,
                                        Rotation3d(0_deg, -5_deg, -90_deg))),
           ApriltagFieldPosition(3, 6,
                                 Pose3d(0.646694302_m, 1.1961170194_m, 0.0378522586_m,
                                        Rotation3d(0_deg, -5_deg, 0_deg))),
           ApriltagFieldPosition(3, 7,
                                 Pose3d(0.5980584834_m, 1.244752836_m, 0.0378522586_m,
                                        Rotation3d(0_deg, -5_deg, 90_deg))),
           ApriltagFieldPosition(3, 8,
                                 Pose3d(0.5494226669_m, 1.1961170174_m, 0.0378522586_m,
                                        Rotation3d(0_deg, -5_deg, 180_deg))),
           ApriltagFieldPosition(4, 5,
                                 Pose3d(-0.5980585826_m, 1.1474812009_m, 0.1018522586_m,
                                        Rotation3d(0_deg, -5_deg, -90_deg))),
           ApriltagFieldPosition(4, 6,
                                 Pose3d(-0.549422766_m, 1.1961170194_m, 0.1018522586_m,
                                        Rotation3d(0_deg, -5_deg, 0_deg))),
           ApriltagFieldPosition(4, 7,
                                 Pose3d(-0.5980585846_m, 1.244752836_m, 0.1018522586_m,
                                        Rotation3d(0_deg, -5_deg, 90_deg))),
           ApriltagFieldPosition(4, 8,
                                 Pose3d(-0.6466944011_m, 1.1961170174_m, 0.1018522586_m,
                                        Rotation3d(0_deg, -5_deg, 180_deg))),
       };

       return ApriltagFieldLayout(positions, 18_mm);
}