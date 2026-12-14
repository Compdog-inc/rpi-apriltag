#pragma once
#include "units.h"

/**
 * @brief Represents a mathematical rotation in 2d space.
 */
class Rotation2d
{
private:
    // The rotation expressed in radians.
    units::angle::radian_t theta;

public:
    /**
     * @brief Creates a Rotation2d instance.
     */
    Rotation2d();

    /**
     * @brief Creates a Rotation2d instance with a specified
     * rotation in radians.
     *
     * @param theta (radian_t) : The specified rotation.
     */
    Rotation2d(units::angle::radian_t theta);

    /**
     * @brief Creates a Rotation2d instance with a specific
     * rotation from a position vector with specified x and
     * y components in meters.
     *
     * @param x (meter_t) : The specified x value.
     * @param y (meter_t) : The specified y value.
     */
    Rotation2d(units::length::meter_t x, units::length::meter_t y);

    /**
     * @brief The rotation in radians.
     * @return The rotation.
     */
    units::angle::radian_t value() const;

    /**
     * @brief The cosine of the rotation.
     * @return The cosine of the rotation.
     */
    double cos() const;

    /**
     * @brief The sine of the rotation.
     * @return The sine of the rotation.
     */
    double sin() const;

    /**
     * @brief The tangent of the rotation.
     * @return The tangent of the rotation.
     */
    double tan() const;

    /**
     * @brief Increments a specifed rotation by another.
     * @param other (const Rotation2d&) : The specified rotation to increment by.
     * @return The sum of the rotations.
     */
    Rotation2d &operator+=(const Rotation2d &other);

    /**
     * @brief Decrements a specified rotation by another.
     * @param other (const Rotation2d&) : The specified rotation to decrement by.
     * @return The difference in rotations.
     */
    Rotation2d &operator-=(const Rotation2d &other);

    /**
     * @brief Multiplies a rotation by a specified scalar.
     * @param scalar (const double&) : The specified scalar.
     * @return The scaled rotation.
     */
    Rotation2d &operator*=(const double &scalar);

    /**
     * @brief Divides a rotation by a specified scalar.
     * @param scalar (const double&) : The specified scalar.
     * @return The scaled rotation.
     */
    Rotation2d &operator/=(const double &scalar);

    /**
     * @brief Inverts the sign of the rotation.
     * @return The opposite-signed rotation.
     */
    Rotation2d operator-() const;

    /**
     * @brief Determines whether two rotations are equal.
     * @param a (const Rotation2d&) : The specified left operand.
     * @param b (const Rotation2d&) : The specified right operand.
     * @return Whether or not the rotations are equal.
     */
    friend bool operator==(const Rotation2d &a, const Rotation2d &b);

    /**
     * @brief Computes the sum of specified rotations.
     * @param a (const Rotation2d&) : The specified left operand.
     * @param b (const Rotation2d&) : The specified right operand.
     * @return The sum of the rotations.
     */
    friend Rotation2d operator+(const Rotation2d &a, const Rotation2d &b);

    /**
     * @brief Computes the difference of specified rotations.
     * @param a (const Rotation2d&) : The specified left operand.
     * @param b (const Rotation2d&) : The specified right operand.
     * @return The difference in rotations.
     */
    friend Rotation2d operator-(const Rotation2d &a, const Rotation2d &b);

    /**
     * @brief Multiplies a rotation by a specific scalar.
     * @param a (const double&) : The specified left operand.
     * @param b (const Rotation2d&) : The specified right operand.
     * @return The scaled rotation.
     */
    friend Rotation2d operator*(const double &a, const Rotation2d &b);

    /**
     * @brief Multiplies a rotation by a specific scalar.
     * @param b (const Rotation2d&) : The specified left operand.
     * @param a (const double&) : The specified right operand.
     * @return The scaled rotation.
     */
    friend Rotation2d operator*(const Rotation2d &b, const double &a);

    /**
     * @brief Divides a rotation by a specific scalar.
     * @param a (const double&) : The specified left operand.
     * @param b (const Rotation2d&) : The specified right operand.
     * @return The scaled rotation.
     */
    friend Rotation2d operator/(const double &a, const Rotation2d &b);

    /**
     * @brief Divides a rotation by a specific scalar.
     * @param b (const Rotation2d&) : The specified left operand.
     * @param a (const double&) : The specified right operand.
     * @return The scaled rotation.
     */
    friend Rotation2d operator/(const Rotation2d &b, const double &a);

    static Rotation2d interpolate(const Rotation2d &a, const Rotation2d &b, double t);
};
