#pragma once
#include "units.h"

/**
 * @brief Represents a mathematical change in pose in 3d space.
 */
class Twist3d
{
public:
    // The change in pose.
    units::length::meter_t dx;
    units::length::meter_t dy;
    units::length::meter_t dz;
    units::angle::radian_t rx;
    units::angle::radian_t ry;
    units::angle::radian_t rz;

    /**
     * @brief Creates a Twist3d instance.
     */
    Twist3d();

    /**
     * @brief Creates a Twist3d instance with a change
     * in translation in meters and rotation in radians
     * as a specified change in pose.
     *
     * @note Counter-clockwise changes in rotation are
     * positive and clockwise are negative.
     *
     * @param dx (meter_t) : The specified change in x.
     * @param dy (meter_t) : The specified change in y.
     * @param dz (meter_t) : The specified change in z.
     * @param rx (radian_t) : The specified change in rotation about the x-axis.
     * @param ry (radian_t) : The specified change in rotation about the y-axis.
     * @param rz (radian_t) : The specified change in rotation about the z-axis.
     */
    Twist3d(units::length::meter_t dx, units::length::meter_t dy, units::length::meter_t dz,
            units::angle::radian_t rx, units::angle::radian_t ry, units::angle::radian_t rz);

    /**
     * @brief Multiplies a twist by a specified scalar.
     * @param scalar (const double&) : The specified scalar.
     * @return The scaled twist.
     */
    Twist3d &operator*=(const double &scalar);

    /**
     * @brief Divides a twist by a specified scalar.
     * @param scalar (const double&) : The specified scalar.
     * @return The scaled twist.
     */
    Twist3d &operator/=(const double &scalar);

    /**
     * @brief Determines whether two twists are equal.
     * @param a (const Twist3d&) : The specified left operand.
     * @param b (const Twist3d&) : The specified right operand.
     * @return Whether or not the twists are equal.
     */
    friend bool operator==(const Twist3d &a, const Twist3d &b);

    /**
     * @brief Multiplies a twist by a specific scalar.
     * @param a (const double&) : The specified left operand.
     * @param b (const Twist3d&) : The specified right operand.
     * @return The scaled twist.
     */
    friend Twist3d operator*(const double &a, const Twist3d &b);

    /**
     * @brief Multiplies a twist by a specific scalar.
     * @param a (const Twist3d&) : The specified left operand.
     * @param b (const double&) : The specified right operand.
     * @return The scaled twist.
     */
    friend Twist3d operator*(const Twist3d &a, const double &b);

    /**
     * @brief Divides a twist by a specific scalar.
     * @param a (const double&) : The specified left operand.
     * @param b (const Twist3d&) : The specified right operand.
     * @return The scaled twist.
     */
    friend Twist3d operator/(const double &a, const Twist3d &b);

    /**
     * @brief Divides a twist by a specific scalar.
     * @param a (const Twist3d&) : The specified left operand.
     * @param b (const double&) : The specified right operand.
     * @return The scaled twist.
     */
    friend Twist3d operator/(const Twist3d &a, const double &b);
};
