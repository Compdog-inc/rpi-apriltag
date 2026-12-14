#pragma once
#include "units.h"
#include "math/geometry/Rotation3d.h"
#include "math/geometry/Translation2d.h"

/**
 * @brief Represents a mathematical translation in 3d space.
 */
class Translation3d
{
private:
    // The translation specified in meters.
    units::length::meter_t x;
    units::length::meter_t y;
    units::length::meter_t z;

public:
    /**
     * @brief Creates a Translation3d instance with x, y, and z equal to 0.
     */
    Translation3d();

    /**
     * @brief Creates a Translation3d instance from a specified 2d translation.
     *
     * @param translation (Translation2d) : The specified 2D translation.
     */
    explicit Translation3d(Translation2d translation);

    /**
     * @brief Creates a Translation3d instance from a specified 3D vector.
     *
     * @param translationVector (Eigen::Vector3d) : The specified 3D vector.
     */
    explicit Translation3d(Eigen::Vector3d translationVector);

    /**
     * @brief Creates a Translation3d instance from a specifed (x,y,z)
     * coordinate in meters.
     *
     * @param x (meter_t) : The specifed x value.
     * @param y (meter_t) : The specified y value.
     * @param z (meter_t) : The specified z value.
     */
    Translation3d(units::length::meter_t x, units::length::meter_t y, units::length::meter_t z);

    /**
     * @brief Creates a Translation3d instance from a specified polar coordinate.
     *
     * @param r (meter_t) : The specified distance from the point of origin (0, 0, 0).
     * @param angle (Rotation3d) : The specified angle.
     */
    Translation3d(units::length::meter_t r, Rotation3d angle);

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
     * @brief This translation's z value in meters
     * @returns the z value.
     */
    units::length::meter_t getZ() const;

    /**
     * @brief Computes a new translation equal to this one rotated by a specified
     * angle in radians.
     *
     * @note Counter-clockwise rotations are positive and clockwise are negative.
     * @param angle (Rotation3d) : The specified angle to be rotated by.
     * @returns The new translation.
     */
    Translation3d rotateBy(Rotation3d angle) const;

    Translation3d rotateAround(Translation3d point, Rotation3d angle) const;

    /**
     * @brief Computes the magnitude of the x,y,z components of the translation
     * in meters.
     *
     * @returns The translation magnitude.
     */
    units::length::meter_t magnitude() const;

    /**
     * @brief Returns the translation as a 3D vector.
     * @return The translation as a 3D vector.
     */
    Eigen::Vector3d getVector() const;

    /**
     * @brief Returns the translation in the X-Y plane as a 2D translation.
     * @return The translation in the X-Y plane as a 2D translation.
     */
    Translation2d toTranslation2d() const;

    /**
     * @brief Increments a specifed translation by another.
     * @param other (const Translation3d&) : The specified translation to increment by.
     * @return The sum of the translations.
     */
    Translation3d &operator+=(const Translation3d &other);

    /**
     * @brief Decrements a specified translation by another.
     * @param other (const Translation3d&) : The specified translation to decrement by.
     * @return The difference in translations.
     */
    Translation3d &operator-=(const Translation3d &other);

    /**
     * @brief Multiplies a translation by a specified scalar.
     * @param scalar (const double&) : The specified scalar.
     * @return The scaled translation.
     */
    Translation3d &operator*=(const double &scalar);

    /**
     * @brief Divides a translation by a specified scalar.
     * @param scalar (const double&) : The specified scalar.
     * @return The scaled translation.
     */
    Translation3d &operator/=(const double &scalar);

    /**
     * @brief Inverts the sign of the translation.
     * @return The opposite-signed translation.
     */
    Translation3d operator-() const;

    /**
     * @brief Determines whether two translations are equal.
     * @param a (const Translation3d&) : The specified left operand.
     * @param b (const Translation3d&) : The specified right operand.
     * @return Whether or not the translations are equal.
     */
    friend bool operator==(const Translation3d &a, const Translation3d &b);

    /**
     * @brief Computes the sum of specified translations.
     * @param a (const Translation3d&) : The specified left operand.
     * @param b (const Translation3d&) : The specified right operand.
     * @return The sum of the translations.
     */
    friend Translation3d operator+(const Translation3d &a, const Translation3d &b);

    /**
     * @brief Computes the difference of specified translations.
     * @param a (const Translation3d&) : The specified left operand.
     * @param b (const Translation3d&) : The specified right operand.
     * @return The difference in translations.
     */
    friend Translation3d operator-(const Translation3d &a, const Translation3d &b);

    /**
     * @brief Multiplies a translation by a specific scalar.
     * @param a (const double&) : The specified left operand.
     * @param b (const Translation3d&) : The specified right operand.
     * @return The scaled translation.
     */
    friend Translation3d operator*(const double &a, const Translation3d &b);

    /**
     * @brief Multiplies a translation by a specific scalar.
     * @param a (const Translation3d&) : The specified left operand.
     * @param b (const double&) : The specified right operand.
     * @return The scaled translation.
     */
    friend Translation3d operator*(const Translation3d &a, const double &b);

    /**
     * @brief Divides a translation by a specific scalar.
     * @param a (const double&) : The specified left operand.
     * @param b (const Translation3d&) : The specified right operand.
     * @return The scaled translation.
     */
    friend Translation3d operator/(const double &a, const Translation3d &b);

    /**
     * @brief Divides a translation by a specific scalar.
     * @param a (const Translation3d&) : The specified left operand.
     * @param b (const double&) : The specified right operand.
     * @return The scaled translation.
     */
    friend Translation3d operator/(const Translation3d &a, const double &b);

    /**
     * Calculates the distance between two translations in 3D space.
     *
     * <p>The distance between translations is defined as √((x₂−x₁)²+(y₂−y₁)²+(z₂−z₁)²).
     *
     * @param other The translation to compute the distance to.
     * @return The distance between the two translations.
     */
    units::length::meter_t getDistance(Translation3d other);
};
