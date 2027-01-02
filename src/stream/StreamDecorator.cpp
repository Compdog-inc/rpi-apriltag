#include "stream/StreamDecorator.h"

#include "math/util/MathUtils.h"

void StreamDecorator::draw2DTagOutlines(CameraDetectionUpdate& update) {
    // Draw detection outlines
    for (auto& obj : update.objects) {
        if (obj.type != CameraDetectionType::Apriltag) continue;

        // Red outline
        for (size_t i = 0; i < obj.corners.size(); ++i) {
            const auto& corner1 = obj.corners[i];
            const auto& corner2 = obj.corners[(i + 1) % obj.corners.size()];
            cv::line(update.bgrFrame, cv::Point(corner1.first, corner1.second),
                     cv::Point(corner2.first, corner2.second), cv::Scalar(0, 0, 0xff), 2);
        }

        // Green cross at center
        cv::Point center(
            static_cast<int>(std::round(obj.corners[0].first + obj.corners[2].first) / 2.0),
            static_cast<int>(std::round(obj.corners[0].second + obj.corners[2].second) / 2.0));
        cv::line(update.bgrFrame, cv::Point(center.x - 5, center.y),
                 cv::Point(center.x + 5, center.y), cv::Scalar(0, 0xff, 0), 2);
        cv::line(update.bgrFrame, cv::Point(center.x, center.y - 5),
                 cv::Point(center.x, center.y + 5), cv::Scalar(0, 0xff, 0), 2);

        // Draw tag id to the top right of tag center, clamp by image bounds
        std::stringstream ss;
        ss << (int)obj.id;
        std::string text = ss.str();
        int fontFace = cv::FONT_HERSHEY_SIMPLEX;
        double fontScale = 0.75;
        int thickness = 2;
        int baseline = 0;
        cv::Size textSize = cv::getTextSize(text, fontFace, fontScale, thickness, &baseline);
        cv::Point textOrg(center.x + 5, center.y - 5);
        // Clamp textOrg to image bounds
        textOrg.x = std::max(0, std::min(textOrg.x, update.bgrFrame.cols - textSize.width));
        textOrg.y = std::max(textSize.height, std::min(textOrg.y, update.bgrFrame.rows - baseline));
        cv::putText(update.bgrFrame, text, textOrg, fontFace, fontScale, cv::Scalar(0, 0xff, 0),
                    thickness);
    }
}

void StreamDecorator::draw3DTagOutlines(CameraDetectionUpdate& update,
                                        const CalibratedCamera& camera,
                                        const std::vector<ApriltagPoseEstimate>& tags,
                                        std::array<cv::Point3f, 4> tagCorners) {
    constexpr double tagDepth = 0.018;  // 18 mm
    constexpr double tagAxisLength = tagDepth;

    std::vector<cv::Point3f> tagCorners3D = {
        tagCorners[0],
        tagCorners[1],
        tagCorners[2],
        tagCorners[3],
        cv::Point3f(tagCorners[0].x, tagCorners[0].y, tagDepth),
        cv::Point3f(tagCorners[1].x, tagCorners[1].y, tagDepth),
        cv::Point3f(tagCorners[2].x, tagCorners[2].y, tagDepth),
        cv::Point3f(tagCorners[3].x, tagCorners[3].y, tagDepth),
    };

    std::vector<cv::Point3f> tagAxis3D = {
        cv::Point3f(0, 0, 0),
        cv::Point3f(-tagAxisLength, 0, 0),
        cv::Point3f(0, -tagAxisLength, 0),
        cv::Point3f(0, 0, tagAxisLength),
    };

    for (const auto& tag : tags) {
        std::vector<cv::Point2f> projectedCorners;

        Transform3d tagPose = convertNWUToEDN(tag.poseBest);

        Eigen::Vector3d rvec = tagPose.getRotation().toVector();
        Eigen::Vector3d tvec = Eigen::Vector3d(tagPose.getTranslation().getX().to<double>(),
                                               tagPose.getTranslation().getY().to<double>(),
                                               tagPose.getTranslation().getZ().to<double>());

        cv::Mat rvecMat(3, 1, CV_64F, rvec.data());
        cv::Mat tvecMat(3, 1, CV_64F, tvec.data());

        cv::projectPoints(tagCorners3D, rvecMat, tvecMat, camera.getCameraMatrix(),
                          camera.getDistortionCoeffs(), projectedCorners);

        // Green bottom square
        for (int i = 0; i < 4; i++) {
            cv::line(update.bgrFrame, projectedCorners[i], projectedCorners[(i + 1) % 4],
                     cv::Scalar(0, 255, 0), 2);
        }

        // Draw axis
        std::vector<cv::Point2f> projectedAxis;
        cv::projectPoints(tagAxis3D, rvecMat, tvecMat, camera.getCameraMatrix(),
                          camera.getDistortionCoeffs(), projectedAxis);
        cv::line(update.bgrFrame, projectedAxis[0], projectedAxis[1], cv::Scalar(0, 255, 0),
                 2);  // X-axis in green (actually y)
        cv::line(update.bgrFrame, projectedAxis[0], projectedAxis[2], cv::Scalar(255, 0, 0),
                 2);  // Y-axis in blue (actually z)
        cv::line(update.bgrFrame, projectedAxis[0], projectedAxis[3], cv::Scalar(0, 0, 255),
                 2);  // Z-axis in red (actually x)

        // Blue vertical edges
        for (int i = 0; i < 4; i++) {
            cv::line(update.bgrFrame, projectedCorners[i], projectedCorners[i + 4],
                     cv::Scalar(255, 0, 0), 2);
        }

        // Draw 2D corner circles
        for (const auto& corner : update.objects[tag.cameraObjectIndex].corners) {
            cv::circle(update.bgrFrame, cv::Point(corner.first, corner.second), 2,
                       cv::Scalar(0, 0, 255), -1);
        }

        // Yellow top square
        for (int i = 4; i < 8; i++) {
            cv::line(update.bgrFrame, projectedCorners[i], projectedCorners[(i + 1) % 4 + 4],
                     cv::Scalar(0, 255, 255), 2);
        }
    }
}
