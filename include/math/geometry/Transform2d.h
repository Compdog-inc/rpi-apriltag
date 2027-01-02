#pragma once
#include "math/geometry/Rotation2d.h"
#include "math/geometry/Translation2d.h"
#include "units.h"

class Pose2d;  // Forward declaration of Pose2d class.

/**
 * @brief Represents a mathematical transformation in 2d space.
 */
class Transform2d {
private:
    // The orientation of the transformation.
    Translation2d translation;
    Rotation2d rotation;

public:
    /**
     * @brief Creates a Transform2d instance.
     */
    Transform2d();

    /**
     * @brief Creates a Transform2d instance specified with a translation
     * and rotation.
     *
     * @param translation (Translation2d) : The specified translation.
     * @param rotation  (Rotation2d) : The specified rotation.
     */
    Transform2d(Translation2d translation, Rotation2d rotation);

    /**
     * @brief Creates a Transform2d instance by a change in specified poses.
     * @param initial (Pose2d) : The specified initial pose.
     * @param final (Pose2d) : The specified final pose.
     */
    Transform2d(Pose2d initial, Pose2d final);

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
     * @brief This transformation's rotation.
     * @return The rotation.
     */
    Rotation2d getRotation() const;

    /**
     * @brief This transformation's translation.
     * @return The translation.
     */
    Translation2d getTranslation() const;

    /**
     * @brief Increments a specifed transformation by another.
     * @param other (const Transform2d&) : The specified transformation to increment by.
     * @return The sum of the transformations.
     */
    Transform2d& operator+=(const Transform2d& other);

    /**
     * @brief Decrements a specified transformation by another.
     * @param other (const Transform2d&) : The specified transformation to decrement by.
     * @return The difference in transformations.
     */
    Transform2d& operator-=(const Transform2d& other);

    /**
     * @brief Multiplies a transformation by a specified scalar.
     * @param scalar (const double&) : The specified scalar.
     * @return The scaled transformation.
     */
    Transform2d& operator*=(const double& scalar);

    /**
     * @brief Divides a transformation by a specified scalar.
     * @param scalar (const double&) : The specified scalar.
     * @return The scaled transformation.
     */
    Transform2d& operator/=(const double& scalar);

    /**
     * @brief Inverts the sign of the transformation;
     * its translation and rotation.
     *
     * @return The opposite-signed transformation.
     */
    Transform2d operator-() const;

    /**
     * @brief Determines whether two transformations are equal.
     * @param a (const Transform2d&) : The specified left operand.
     * @param b (const Transform2d&) : The specified right operand.
     * @return Whether or not the transformations are equal.
     */
    friend bool operator==(const Transform2d& a, const Transform2d& b);

    /**
     * @brief Computes the sum of specified transformations.
     * @param a (const Transform2d&) : The specified left operand.
     * @param b (const Transform2d&) : The specified right operand.
     * @return The sum of the transformations.
     */
    friend Transform2d operator+(const Transform2d& a, const Transform2d& b);

    /**
     * @brief Computes the difference of specified transformations.
     * @param a (const Transform2d&) : The specified left operand.
     * @param b (const Transform2d&) : The specified right operand.
     * @return The difference in transformations.
     */
    friend Transform2d operator-(const Transform2d& a, const Transform2d& b);

    /**
     * @brief Multiplies a transformation by a specific scalar.
     * @param a (const double&) : The specified left operand.
     * @param b (const Transform2d&) : The specified right operand.
     * @return The scaled transformation.
     */
    friend Transform2d operator*(const double& a, const Transform2d& b);

    /**
     * @brief Multiplies a transformation by a specific scalar.
     * @param b (const Transform2d&) : The specified left operand.
     * @param a (const double&) : The specified right operand.
     * @return The scaled transformation.
     */
    friend Transform2d operator*(const Transform2d& b, const double& a);

    /**
     * @brief Divides a transformation by a specific scalar.
     * @param a (const double&) : The specified left operand.
     * @param b (const Transform2d&) : The specified right operand.
     * @return The scaled transformation.
     */
    friend Transform2d operator/(const double& a, const Transform2d& b);

    /**
     * @brief Divides a transformation by a specific scalar.
     * @param b (const Transform2d&) : The specified left operand.
     * @param a (const double&) : The specified right operand.
     * @return The scaled transformation.
     */
    friend Transform2d operator/(const Transform2d& b, const double& a);
};
