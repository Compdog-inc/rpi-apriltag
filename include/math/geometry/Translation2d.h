#pragma once
#include "units.h"
#include "math/geometry/Rotation2d.h"

/**
 * @brief Represents a mathematical translation in 2d space.
 */
class Translation2d
{
private:
    // The translation specified in meters.
    units::length::meter_t x;
    units::length::meter_t y;

public:
    /**
     * @brief Creates a Translation2d instance with x and y equal to 0.
     */
    Translation2d();

    /**
     * @brief Creates a Translation2d instance from a specifed (x,y)
     * coordinate in meters.
     *
     * @param x (meter_t) : The specifed x value.
     * @param y (meter_t) : The specified y value.
     */
    Translation2d(units::length::meter_t x, units::length::meter_t y);

    /**
     * @brief Creates a Translation2d instance from a specified polar (r, theta)
     * coordinate.
     *
     * @note The x-axis is the initial side angles are measured from such that a
     * counter-clockwise rotation is positive a clockwise is negative.
     *
     * @param r (meter_t) : The specified distance from the point of origin (0, 0).
     * @param theta (Rotation2d) : The specified angle.
     */
    Translation2d(units::length::meter_t r, Rotation2d theta);

    /**
     * @brief This translation's x value in meters.
     * @returns the x value.
     */
    units::length::meter_t getX() const;

    /**
     * @brief This translation's y value in meters
     * @returns the y value.
     */
    units::length::meter_t getY() const;

    /**
     * @brief Computes a new translation equal to this one rotated by a specified
     * angle in radians.
     *
     * @note Counter-clockwise rotations are positive and clockwise are negative.
     * @param theta (Rotation2d) : The specified angle to be rotated by.
     * @returns The new translation.
     */
    Translation2d rotateBy(Rotation2d theta) const;

    /**
     * @brief Computes the magnitude of the x-y components of the translation
     * in meters.
     *
     * @returns The translation magnitude.
     */
    units::length::meter_t magnitude() const;

    /**
     * @brief Increments a specifed translation by another.
     * @param other (const Translation2d&) : The specified translation to increment by.
     * @return The sum of the translations.
     */
    Translation2d &operator+=(const Translation2d &other);

    /**
     * @brief Decrements a specified translation by another.
     * @param other (const Translation2d&) : The specified translation to decrement by.
     * @return The difference in translations.
     */
    Translation2d &operator-=(const Translation2d &other);

    /**
     * @brief Multiplies a translation by a specified scalar.
     * @param scalar (const double&) : The specified scalar.
     * @return The scaled translation.
     */
    Translation2d &operator*=(const double &scalar);

    /**
     * @brief Divides a translation by a specified scalar.
     * @param scalar (const double&) : The specified scalar.
     * @return The scaled translation.
     */
    Translation2d &operator/=(const double &scalar);

    /**
     * @brief Inverts the sign of the translation.
     * @return The opposite-signed translation.
     */
    Translation2d operator-() const;

    /**
     * @brief Determines whether two translations are equal.
     * @param a (const Translation2d&) : The specified left operand.
     * @param b (const Translation2d&) : The specified right operand.
     * @return Whether or not the translations are equal.
     */
    friend bool operator==(const Translation2d &a, const Translation2d &b);

    /**
     * @brief Computes the sum of specified translations.
     * @param a (const Translation2d&) : The specified left operand.
     * @param b (const Translation2d&) : The specified right operand.
     * @return The sum of the translations.
     */
    friend Translation2d operator+(const Translation2d &a, const Translation2d &b);

    /**
     * @brief Computes the difference of specified translations.
     * @param a (const Translation2d&) : The specified left operand.
     * @param b (const Translation2d&) : The specified right operand.
     * @return The difference in translations.
     */
    friend Translation2d operator-(const Translation2d &a, const Translation2d &b);

    /**
     * @brief Multiplies a translation by a specific scalar.
     * @param a (const double&) : The specified left operand.
     * @param b (const Translation2d&) : The specified right operand.
     * @return The scaled translation.
     */
    friend Translation2d operator*(const double &a, const Translation2d &b);

    /**
     * @brief Multiplies a translation by a specific scalar.
     * @param a (const Translation2d&) : The specified left operand.
     * @param b (const double&) : The specified right operand.
     * @return The scaled translation.
     */
    friend Translation2d operator*(const Translation2d &a, const double &b);

    /**
     * @brief Divides a translation by a specific scalar.
     * @param a (const double&) : The specified left operand.
     * @param b (const Translation2d&) : The specified right operand.
     * @return The scaled translation.
     */
    friend Translation2d operator/(const double &a, const Translation2d &b);

    /**
     * @brief Divides a translation by a specific scalar.
     * @param a (const Translation2d&) : The specified left operand.
     * @param b (const double&) : The specified right operand.
     * @return The scaled translation.
     */
    friend Translation2d operator/(const Translation2d &a, const double &b);

    /**
     * Calculates the distance between two translations in 2D space.
     *
     * <p>The distance between translations is defined as √((x₂−x₁)²+(y₂−y₁)²).
     *
     * @param other The translation to compute the distance to.
     * @return The distance between the two translations.
     */
    double getDistance(Translation2d other) const;
};
