#pragma once
#include "units.h"
#include "math/geometry/Rotation2d.h"
#include "math/geometry/Transform2d.h"
#include "math/geometry/Translation2d.h"
#include "math/geometry/Twist2d.h"

/**
 * @brief Represents a position on a 2d plane that has a specified orientation.
 */
class Pose2d
{
private:
    Translation2d translation;
    Rotation2d rotation;

public:
    /**
     * @brief Creates a Pose2d instance.
     */
    Pose2d();

    /**
     * @brief Creates a Pose2d instance with specified
     * position in meters and orientation in radians.
     *
     * @param x (meter_t) : The specified x coordinate.
     * @param y (meter_t) : The specified y coordinate.
     * @param theta (radian_t) : The specified heading.
     */
    Pose2d(units::length::meter_t x, units::length::meter_t y, units::angle::radian_t theta);

    /**
     * @brief Creates a Pose2d instance with specified
     * mathematical translation and rotation of a 2d
     * plane.
     *
     * @param translation (Translation2d) : The specified translation.
     * @param rotation  (Rotation2d) : The specified rotation.
     */
    Pose2d(Translation2d translation, Rotation2d rotation);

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
     * @brief The rotation of the pose.
     * @return The rotation.
     */
    Rotation2d getRotation() const;

    /**
     * @brief The translation of the pose.
     * @return The translation.
     */
    Translation2d getTranslation() const;

    /**
     * @brief Sets the x coordinate of the pose in meters.
     * @param x (meter_t) : The x value to set.
     * @return Reference to this pose (for chaining).
     */
    Pose2d &setX(units::length::meter_t x);

    /**
     * @brief Sets the y coordinate of the pose in meters.
     * @param y (meter_t) : The y value to set.
     * @return Reference to this pose (for chaining).
     */
    Pose2d &setY(units::length::meter_t y);

    /**
     * @brief Sets the translation of the pose.
     * @param translation (Translation2d) : The translation to set.
     * @return Reference to this pose (for chaining).
     */
    Pose2d &setTranslation(Translation2d translation);

    /**
     * @brief Sets the rotation of the pose.
     * @param rotation (Rotation2d) : The rotation to set.
     * @return Reference to this pose (for chaining).
     */
    Pose2d &setRotation(Rotation2d rotation);

    /**
     * @brief Sets the heading (theta) of the pose.
     * @param theta (radian_t) : The rotation to set.
     * @return Reference to this pose (for chaining).
     */
    Pose2d &setTheta(units::angle::radian_t theta);

    /**
     * @brief Sets the full pose from x, y, and theta.
     * @param x (meter_t) : The x value to set.
     * @param y (meter_t) : The y value to set.
     * @param theta (radian_t) : The rotation to set.
     * @return Reference to this pose (for chaining).
     */
    Pose2d &setPose(units::length::meter_t x, units::length::meter_t y,
                    units::angle::radian_t theta);

    /**
     * @brief Sets the full pose from a translation and rotation.
     * @param translation (Translation2d) : The translation to set.
     * @param rotation (Rotation2d) : The rotation to set.
     * @return Reference to this pose (for chaining).
     */
    Pose2d &setPose(Translation2d translation, Rotation2d rotation);

    /**
     * @brief Computes an updated pose by applying a specified twist.
     * @param twist (Twist2d&) : The specified twist.
     * @return The updated pose.
     */
    Pose2d exp(Twist2d twist) const;

    /**
     * @brief Computes a twist that maps this pose to the specified
     * end pose.
     *
     * @param end (Pose2d&) : The specified end pose.
     * @return The twist.
     */
    Twist2d log(Pose2d end) const;

    /**
     * @brief Computes a current pose that is this pose relative to
     * the specified point of origin pose.
     *
     * @param other (Pose2d) : The specified point of origin pose.
     * @return This current pose relative to the specified pose.
     */
    Pose2d relativeTo(Pose2d other) const;

    /**
     * @brief Increments a specifed pose transformations by another.
     * @param other (const Transform2d&) : The specified transformation to increment by.
     * @return The sum of the poses.
     */
    Pose2d &operator+=(const Transform2d &transform);

    /**
     * @brief Decrements a specifed pose transformations by another.
     * @param other (const Transform2d&) : The specified transformation to decrement by.
     * @return The difference in poses.
     */
    Pose2d &operator-=(const Transform2d &transform);

    /**
     * @brief Determines whether two poses are equal.
     * @param a (const Pose2d&) : The specified left operand.
     * @param b (const Pose2d&) : The specified right operand.
     * @return Whether or not the poses are equal.
     */
    friend bool operator==(const Pose2d &a, const Pose2d &b);

    /**
     * @brief Computes the sum of a specified pose and transformation.
     * @param a (const Pose2d&) : The specified left operand.
     * @param b (const Transform2d&) : The specified right operand.
     * @return The summed pose.
     */
    friend Pose2d operator+(const Pose2d &a, Transform2d &b);

    /**
     * @brief Computes the difference of a specified pose and transformation.
     * @param a (const Pose2d&) : The specified left operand.
     * @param b (const Transform2d&) : The specified right operand.
     * @return The subtracted from pose.
     */
    friend Pose2d operator-(const Pose2d &a, Transform2d &b);

    // TODO change this? our minus operator is different from WPILib's which effectively does this.
    // why?

    Transform2d wpilibMinus(Pose2d other) const
    {
        const auto pose = this->relativeTo(other);
        return Transform2d{pose.getTranslation(), pose.getRotation()};
    }

    Pose2d wpilibPlus(Transform2d other) const
    {
        return Pose2d(translation + other.getTranslation().rotateBy(rotation),
                      other.getRotation() + rotation);
    }

    static Pose2d interpolate(const Pose2d &a, const Pose2d &b, double t);
};
