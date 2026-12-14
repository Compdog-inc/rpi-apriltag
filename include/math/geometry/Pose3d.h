#pragma once

#include "units.h"
#include "math/geometry/Pose2d.h"
#include "math/geometry/Rotation3d.h"
#include "math/geometry/Transform3d.h"
#include "math/geometry/Translation3d.h"
#include "math/geometry/Twist3d.h"

/**
 * @brief Represents a position on a 3d space that has a specified orientation.
 */
class Pose3d
{
private:
    Translation3d translation;
    Rotation3d rotation;

public:
    /**
     * @brief Creates a Pose3d instance.
     */
    Pose3d();

    /**
     * @brief Creates a Pose3d instance from a Pose2d.
     * @param pose (Pose2d) : The specified 2D pose.
     */
    explicit Pose3d(Pose2d pose);

    /**
     * @brief Creates a Pose3d instance with specified
     * position in meters and orientation.
     *
     * @param x (meter_t) : The specified x coordinate.
     * @param y (meter_t) : The specified y coordinate.
     * @param z (meter_t) : The specified z coordinate.
     * @param rotation (Rotation3d) : The specified orientation.
     */
    Pose3d(units::length::meter_t x, units::length::meter_t y, units::length::meter_t z,
           Rotation3d rotation);

    /**
     * @brief Creates a Pose3d instance with specified
     * mathematical translation and rotation of a 3d
     * plane.
     *
     * @param translation (Translation3d) : The specified translation.
     * @param rotation  (Rotation3d) : The specified rotation.
     */
    Pose3d(Translation3d translation, Rotation3d rotation);

    /**
     * @brief The x coordinate of the pose in meters.
     * @return The x value.
     */
    units::length::meter_t getX() const;

    /**
     * @brief The y coordinate of the pose in meters.
     * @return The y value.
     */
    units::length::meter_t getY() const;

    /**
     * @brief The z coordinate of the pose in meters.
     * @return The z value.
     */
    units::length::meter_t getZ() const;

    /**
     * @brief The rotation of the pose.
     * @return The rotation.
     */
    Rotation3d getRotation() const;

    /**
     * @brief The translation of the pose.
     * @return The translation.
     */
    Translation3d getTranslation() const;

    /**
     * @brief Sets the x coordinate of the pose in meters.
     * @param x (meter_t) : The x value to set.
     * @return Reference to this pose (for chaining).
     */
    Pose3d &setX(units::length::meter_t x);

    /**
     * @brief Sets the y coordinate of the pose in meters.
     * @param y (meter_t) : The y value to set.
     * @return Reference to this pose (for chaining).
     */
    Pose3d &setY(units::length::meter_t y);

    /**
     * @brief Sets the z coordinate of the pose in meters.
     * @param z (meter_t) : The z value to set.
     * @return Reference to this pose (for chaining).
     */
    Pose3d &setZ(units::length::meter_t z);

    /**
     * @brief Sets the translation of the pose.
     * @param translation (Translation3d) : The translation to set.
     * @return Reference to this pose (for chaining).
     */
    Pose3d &setTranslation(Translation3d translation);

    /**
     * @brief Sets the rotation of the pose.
     * @param rotation (Rotation3d) : The rotation to set.
     * @return Reference to this pose (for chaining).
     */
    Pose3d &setRotation(Rotation3d rotation);

    /**
     * @brief Sets the full pose from x, y, and theta.
     * @param x (meter_t) : The x value to set.
     * @param y (meter_t) : The y value to set.
     * @param z (meter_t) : The z value to set.
     * @param rotation (Rotation3d) : The rotation to set.
     * @return Reference to this pose (for chaining).
     */
    Pose3d &setPose(units::length::meter_t x, units::length::meter_t y, units::length::meter_t z,
                    Rotation3d rotation);

    /**
     * @brief Sets the full pose from a translation and rotation.
     * @param translation (Translation3d) : The translation to set.
     * @param rotation (Rotation3d) : The rotation to set.
     * @return Reference to this pose (for chaining).
     */
    Pose3d &setPose(Translation3d translation, Rotation3d rotation);

    /**
     * @brief Computes an updated pose by applying a specified twist.
     * @param twist (Twist3d&) : The specified twist.
     * @return The updated pose.
     */
    Pose3d exp(Twist3d twist) const;

    /**
     * @brief Computes a twist that maps this pose to the specified
     * end pose.
     *
     * @param end (Pose3d&) : The specified end pose.
     * @return The twist.
     */
    Twist3d log(Pose3d end) const;

    /**
     * @brief Computes a current pose that is this pose relative to
     * the specified point of origin pose.
     *
     * @param other (Pose3d) : The specified point of origin pose.
     * @return This current pose relative to the specified pose.
     */
    Pose3d relativeTo(Pose3d other) const;

    /**
     * @brief Computes a Pose2d instance from this pose.
     * @return A Pose2d representing the XY plane of this pose.
     */
    Pose2d toPose2d() const;

    /**
     * @brief Increments a specifed pose transformations by another.
     * @param other (const Transform3d&) : The specified transformation to increment by.
     * @return The sum of the poses.
     */
    Pose3d &operator+=(const Transform3d &transform);

    /**
     * @brief Decrements a specifed pose transformations by another.
     * @param other (const Transform3d&) : The specified transformation to decrement by.
     * @return The difference in poses.
     */
    Pose3d &operator-=(const Transform3d &transform);

    /**
     * @brief Determines whether two poses are equal.
     * @param a (const Pose3d&) : The specified left operand.
     * @param b (const Pose3d&) : The specified right operand.
     * @return Whether or not the poses are equal.
     */
    friend bool operator==(const Pose3d &a, const Pose3d &b);

    /**
     * @brief Computes the sum of a specified pose and transformation.
     * @param a (const Pose3d&) : The specified left operand.
     * @param b (const Transform3d&) : The specified right operand.
     * @return The summed pose.
     */
    friend Pose3d operator+(const Pose3d &a, Transform3d &b);

    /**
     * @brief Computes the difference of a specified pose and transformation.
     * @param a (const Pose3d&) : The specified left operand.
     * @param b (const Transform3d&) : The specified right operand.
     * @return The subtracted from pose.
     */
    friend Pose3d operator-(const Pose3d &a, Transform3d &b);

    // TODO change this? our minus operator is different from WPILib's which effectively does this.
    // why?

    Transform3d wpilibMinus(Pose3d other)
    {
        const auto pose = this->relativeTo(other);
        return Transform3d{pose.getTranslation(), pose.getRotation()};
    }

    Pose3d wpilibPlus(Transform3d other)
    {
        return Pose3d(translation + other.getTranslation().rotateBy(rotation),
                      other.getRotation() + rotation);
    }

    static Pose3d interpolate(const Pose3d &a, const Pose3d &b, double t);
};
