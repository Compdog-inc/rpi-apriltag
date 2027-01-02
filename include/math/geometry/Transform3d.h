#pragma once

#include "math/geometry/Rotation3d.h"
#include "math/geometry/Translation3d.h"
#include "units.h"

class Pose3d;  // Forward declaration of Pose3d class.

/**
 * @brief Represents a mathematical transformation in 3d space.
 */
class Transform3d {
private:
    // The orientation of the transformation.
    Translation3d translation;
    Rotation3d rotation;

public:
    /**
     * @brief Creates a Transform3d instance.
     */
    Transform3d();

    /**
     * @brief Creates a Transform3d instance specified with a translation
     * and rotation.
     *
     * @param translation (Translation3d) : The specified translation.
     * @param rotation  (Rotation3d) : The specified rotation.
     */
    Transform3d(Translation3d translation, Rotation3d rotation);

    /**
     * @brief Creates a Transform3d instance by a change in specified poses.
     * @param initial (Pose3d) : The specified initial pose.
     * @param final (Pose3d) : The specified final pose.
     */
    Transform3d(Pose3d initial, Pose3d final);

    /**
     * @brief This transformation's x value in meters.
     * @return The x value.
     */
    units::length::meter_t getX() const;

    /**
     * @brief This transformation's y value in meters.
     * @return The y value.
     */
    units::length::meter_t getY() const;

    /**
     * @brief This transformation's z value in meters.
     * @return The z value.
     */
    units::length::meter_t getZ() const;

    /**
     * @brief This transformation's rotation.
     * @return The rotation.
     */
    Rotation3d getRotation() const;

    /**
     * @brief This transformation's translation.
     * @return The translation.
     */
    Translation3d getTranslation() const;

    /**
     * @brief Increments a specifed transformation by another.
     * @param other (const Transform3d&) : The specified transformation to increment by.
     * @return The sum of the transformations.
     */
    Transform3d& operator+=(const Transform3d& other);

    /**
     * @brief Decrements a specified transformation by another.
     * @param other (const Transform3d&) : The specified transformation to decrement by.
     * @return The difference in transformations.
     */
    Transform3d& operator-=(const Transform3d& other);

    /**
     * @brief Multiplies a transformation by a specified scalar.
     * @param scalar (const double&) : The specified scalar.
     * @return The scaled transformation.
     */
    Transform3d& operator*=(const double& scalar);

    /**
     * @brief Divides a transformation by a specified scalar.
     * @param scalar (const double&) : The specified scalar.
     * @return The scaled transformation.
     */
    Transform3d& operator/=(const double& scalar);

    /**
     * @brief Inverts the sign of the transformation;
     * its translation and rotation.
     *
     * @return The opposite-signed transformation.
     */
    Transform3d operator-() const;

    /**
     * @brief Determines whether two transformations are equal.
     * @param a (const Transform3d&) : The specified left operand.
     * @param b (const Transform3d&) : The specified right operand.
     * @return Whether or not the transformations are equal.
     */
    friend bool operator==(const Transform3d& a, const Transform3d& b);

    /**
     * @brief Computes the sum of specified transformations.
     * @param a (const Transform3d&) : The specified left operand.
     * @param b (const Transform3d&) : The specified right operand.
     * @return The sum of the transformations.
     */
    friend Transform3d operator+(const Transform3d& a, const Transform3d& b);

    /**
     * @brief Computes the difference of specified transformations.
     * @param a (const Transform3d&) : The specified left operand.
     * @param b (const Transform3d&) : The specified right operand.
     * @return The difference in transformations.
     */
    friend Transform3d operator-(const Transform3d& a, const Transform3d& b);

    /**
     * @brief Multiplies a transformation by a specific scalar.
     * @param a (const double&) : The specified left operand.
     * @param b (const Transform3d&) : The specified right operand.
     * @return The scaled transformation.
     */
    friend Transform3d operator*(const double& a, const Transform3d& b);

    /**
     * @brief Multiplies a transformation by a specific scalar.
     * @param b (const Transform3d&) : The specified left operand.
     * @param a (const double&) : The specified right operand.
     * @return The scaled transformation.
     */
    friend Transform3d operator*(const Transform3d& b, const double& a);

    /**
     * @brief Divides a transformation by a specific scalar.
     * @param a (const double&) : The specified left operand.
     * @param b (const Transform3d&) : The specified right operand.
     * @return The scaled transformation.
     */
    friend Transform3d operator/(const double& a, const Transform3d& b);

    /**
     * @brief Divides a transformation by a specific scalar.
     * @param b (const Transform3d&) : The specified left operand.
     * @param a (const double&) : The specified right operand.
     * @return The scaled transformation.
     */
    friend Transform3d operator/(const Transform3d& b, const double& a);
};
