#pragma once
#include "units.h"

/**
 * @brief Represents a mathematical change in pose in 2d space.
 */
class Twist2d
{
public:
    // The change in pose.
    units::length::meter_t dx;
    units::length::meter_t dy;
    units::angle::radian_t dtheta;

    /**
     * @brief Creates a Twist2d instance.
     */
    Twist2d();

    /**
     * @brief Creates a Twist2d instance with a change
     * in translation in meters and rotation in radians
     * as a specified change in pose.
     *
     * @note Counter-clockwise changes in rotation are
     * positive and clockwise are negative.
     *
     * @param dx (meter_t) : The specified change in x.
     * @param dy (meter_t) : The specified change in y.
     * @param dtheta : The specified change in rotation.
     */
    Twist2d(units::length::meter_t dx, units::length::meter_t dy, units::angle::radian_t dtheta);

    /**
     * @brief Multiplies a twist by a specified scalar.
     * @param scalar (const double&) : The specified scalar.
     * @return The scaled twist.
     */
    Twist2d &operator*=(const double &scalar);

    /**
     * @brief Divides a twist by a specified scalar.
     * @param scalar (const double&) : The specified scalar.
     * @return The scaled twist.
     */
    Twist2d &operator/=(const double &scalar);

    /**
     * @brief Determines whether two twists are equal.
     * @param a (const Twist2d&) : The specified left operand.
     * @param b (const Twist2d&) : The specified right operand.
     * @return Whether or not the twists are equal.
     */
    friend bool operator==(const Twist2d &a, const Twist2d &b);

    /**
     * @brief Multiplies a twist by a specific scalar.
     * @param a (const double&) : The specified left operand.
     * @param b (const Twist2d&) : The specified right operand.
     * @return The scaled twist.
     */
    friend Twist2d operator*(const double &a, const Twist2d &b);

    /**
     * @brief Multiplies a twist by a specific scalar.
     * @param a (const Twist2d&) : The specified left operand.
     * @param b (const double&) : The specified right operand.
     * @return The scaled twist.
     */
    friend Twist2d operator*(const Twist2d &a, const double &b);

    /**
     * @brief Divides a twist by a specific scalar.
     * @param a (const double&) : The specified left operand.
     * @param b (const Twist2d&) : The specified right operand.
     * @return The scaled twist.
     */
    friend Twist2d operator/(const double &a, const Twist2d &b);

    /**
     * @brief Divides a twist by a specific scalar.
     * @param a (const Twist2d&) : The specified left operand.
     * @param b (const double&) : The specified right operand.
     * @return The scaled twist.
     */
    friend Twist2d operator/(const Twist2d &a, const double &b);
};
