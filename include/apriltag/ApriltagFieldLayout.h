#pragma once

#include <array>
#include <optional>
#include <string>
#include <vector>

#include "apriltag/FieldLayoutNames.h"
#include "math/geometry/Pose3d.h"
#include "opencv2/geometry.hpp"
#include "units.h"

/**
 * @brief Represents the position of an AprilTag on the field.
 */
struct ApriltagFieldPosition {
    /**
     * @brief The ID of the AprilTag.
     */
    uint8_t id;

    /**
     * @brief A unique identifier for the AprilTag (1 - 255).
     * This is used to distinguish between multiple AprilTags with the same ID.
     * 0 means no discriminator.
     */
    uint8_t discriminator;

    /**
     * @brief The pose of the AprilTag in the field coordinate system.
     */
    Pose3d pose;

    ApriltagFieldPosition(uint8_t id, const Pose3d& pose) : id(id), discriminator(0), pose(pose) {}

    ApriltagFieldPosition(uint8_t id, uint8_t discriminator, const Pose3d& pose)
        : id(id), discriminator(discriminator), pose(pose) {}
};

/**
 * @brief Represents the layout of AprilTags on the field, including their
 * positions and size.
 */
class ApriltagFieldLayout {
public:
    /**
     * @brief Constructs an ApriltagFieldLayout with a given set of field
     * positions and tag size.
     * @param positions The positions of the AprilTags in the field.
     * @param tagSize The size of each AprilTag in meters.
     */
    ApriltagFieldLayout(std::vector<ApriltagFieldPosition> positions,
                        units::length::meter_t tagSize, std::string name = "")
        : positions(positions), tagSize(tagSize), name(std::move(name)) {}

    /**
     * @brief Returns the pose of the AprilTag with the given ID and
     * discriminator, if it exists in the layout.
     */
    std::optional<Pose3d> getTagPose(uint8_t id, uint8_t discriminator) const;

    std::vector<Pose3d> getAllTagPoses() const;

    const std::vector<ApriltagFieldPosition>& getAllTags() const {
        return positions;
    }

    /**
     * @brief Returns the size of the AprilTags in meters.
     */
    units::length::meter_t getTagSize() const;

    /**
     * @brief Returns the local coordinates of the corners of an AprilTag in the
     * tag's frame. The order of the corners is BR,BL,TL,TR.
     */
    std::array<cv::Point3f, 4> getLocalTagCorners() const;

    /**
     * @brief Returns the corners of the AprilTag with the given ID and
     * discriminator in the field coordinate system, if it exists in the layout.
     * The order of the corners is BR,BL,TL,TR.
     * @note This returns in the OpenCV EDN coordinate system!!
     */
    std::optional<std::array<cv::Point3f, 4>> getFieldTagCorners(uint8_t id,
                                                                 uint8_t discriminator) const;

    static ApriltagFieldLayout create2027OverrideFieldLayout();
    static std::vector<std::string> availableFieldLayouts();
    static ApriltagFieldLayout createFieldLayout(const std::string& name);
    const std::string& getName() const {
        return name;
    }

private:
    std::vector<ApriltagFieldPosition> positions;
    units::length::meter_t tagSize;
    std::string name;
};