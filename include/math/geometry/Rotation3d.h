#pragma once
#include "Eigen/Geometry"
#include "units.h"
#include "math/geometry/Rotation2d.h"

/**
 * @brief Represents a mathematical rotation in 3d space.
 */
class Rotation3d
{
private:
    // The rotation expressed as a quaternion.
    Eigen::Quaterniond quaternion;

public:
    /**
     * @brief Creates a Rotation3d instance.
     */
    Rotation3d();

    /**
     * @brief Creates a Rotation3d instance with a specified
     * rotation as a quaternion.
     *
     * @param q (const Eigen::Quaternion<double>&) : The specified rotation.
     */
    explicit Rotation3d(const Eigen::Quaterniond &q);

    /**
     * @brief Creates a Rotation3d instance with a specified
     * rotation as a rotation matrix.
     *
     * @param rotationMatrix (const Eigen::Matrix3d&) : The specified rotation.
     */
    explicit Rotation3d(const Eigen::Matrix3d &rotationMatrix);

    /**
     * @brief Creates a Rotation3d instance with a specified
     * rotation as a rotation vector.
     *
     * @param rotationVector (const Eigen::Vector3d&) : The specified rotation.
     */
    explicit Rotation3d(const Eigen::Vector3d &rotationVector);

    /**
     * @brief Creates a Rotation3d instance using specified
     * roll, pitch, and yaw values.
     *
     * @param roll (radian_t) : The specified roll value (X axis).
     * @param pitch (radian_t) : The specified pitch value (Y axis).
     * @param yaw (radian_t) : The specified yaw value (Z axis).
     */
    Rotation3d(units::angle::radian_t roll, units::angle::radian_t pitch,
               units::angle::radian_t yaw);

    /**
     * @brief Creates a Rotation3d instance from a specified 2d rotation.
     *
     * @param rotation (Rotation2d) : The specified 2d rotation, used as yaw.
     */
    explicit Rotation3d(Rotation2d rotation);

    Eigen::Quaterniond getQuaternion() const;

    /**
     * @brief The rotation axis as a 3D vector.
     * @return The rotation axis.
     */
    Eigen::Vector3d axis() const;

    /**
     * @brief The rotation angle in radians.
     * @return The rotation.
     */
    units::angle::radian_t angle() const;

    /**
     * @brief The rotation angle around the X axis.
     */
    units::angle::radian_t x() const;

    /**
     * @brief The rotation angle around the Y axis.
     */
    units::angle::radian_t y() const;

    /**
     * @brief The rotation angle around the Z axis.
     */
    units::angle::radian_t z() const;

    /**
     * @brief The rotation as a Euler angles vector.
     * @return The Euler angles vector.
     */
    Eigen::Vector3d toEuler() const;

    /**
     * @brief The rotation as a 3D rotation vector.
     * @return The rotation vector.
     */
    Eigen::Vector3d toVector() const;

    /**
     * @brief The X-Y plane component of the rotation as a 2D rotation.
     * @return The X-Y plane component of the rotation as a 2D rotation.
     */
    Rotation2d toRotation2d() const;

    /**
     * @brief Increments a specifed rotation by another.
     * @param other (const Rotation3d&) : The specified rotation to increment by.
     * @return The sum of the rotations.
     */
    Rotation3d &operator+=(const Rotation3d &other);

    /**
     * @brief Decrements a specified rotation by another.
     * @param other (const Rotation3d&) : The specified rotation to decrement by.
     * @return The difference in rotations.
     */
    Rotation3d &operator-=(const Rotation3d &other);

    /**
     * @brief Multiplies a rotation by a specified scalar.
     * @param scalar (const double&) : The specified scalar.
     * @return The scaled rotation.
     */
    Rotation3d &operator*=(const double &scalar);

    /**
     * @brief Divides a rotation by a specified scalar.
     * @param scalar (const double&) : The specified scalar.
     * @return The scaled rotation.
     */
    Rotation3d &operator/=(const double &scalar);

    /**
     * @brief Inverts the sign of the rotation.
     * @return The opposite-signed rotation.
     */
    Rotation3d operator-() const;

    /**
     * @brief Determines whether two rotations are equal.
     * @param a (const Rotation3d&) : The specified left operand.
     * @param b (const Rotation3d&) : The specified right operand.
     * @return Whether or not the rotations are equal.
     */
    friend bool operator==(const Rotation3d &a, const Rotation3d &b);

    /**
     * @brief Computes the sum of specified rotations.
     * @param a (const Rotation3d&) : The specified left operand.
     * @param b (const Rotation3d&) : The specified right operand.
     * @return The sum of the rotations.
     */
    friend Rotation3d operator+(const Rotation3d &a, const Rotation3d &b);

    /**
     * @brief Computes the difference of specified rotations.
     * @param a (const Rotation3d&) : The specified left operand.
     * @param b (const Rotation3d&) : The specified right operand.
     * @return The difference in rotations.
     */
    friend Rotation3d operator-(const Rotation3d &a, const Rotation3d &b);

    /**
     * @brief Multiplies a rotation by a specific scalar.
     * @param a (const double&) : The specified left operand.
     * @param b (const Rotation3d&) : The specified right operand.
     * @return The scaled rotation.
     */
    friend Rotation3d operator*(const double &a, const Rotation3d &b);

    /**
     * @brief Multiplies a rotation by a specific scalar.
     * @param b (const Rotation3d&) : The specified left operand.
     * @param a (const double&) : The specified right operand.
     * @return The scaled rotation.
     */
    friend Rotation3d operator*(const Rotation3d &b, const double &a);

    /**
     * @brief Divides a rotation by a specific scalar.
     * @param a (const double&) : The specified left operand.
     * @param b (const Rotation3d&) : The specified right operand.
     * @return The scaled rotation.
     */
    friend Rotation3d operator/(const double &a, const Rotation3d &b);

    /**
     * @brief Divides a rotation by a specific scalar.
     * @param b (const Rotation3d&) : The specified left operand.
     * @param a (const double&) : The specified right operand.
     * @return The scaled rotation.
     */
    friend Rotation3d operator/(const Rotation3d &b, const double &a);
};
