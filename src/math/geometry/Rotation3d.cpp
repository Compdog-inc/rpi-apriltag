#include "math/geometry/Rotation3d.h"

#include <math.h>

using namespace units::angle;
using namespace units::literals;

Rotation3d::Rotation3d() : quaternion(Eigen::Quaterniond::Identity()) {}

Rotation3d::Rotation3d(const Eigen::Quaterniond &q) : quaternion(q) {}

Rotation3d::Rotation3d(const Eigen::Matrix3d &rotationMatrix) : quaternion(rotationMatrix) {}

Rotation3d::Rotation3d(const Eigen::Vector3d &rotationVector)
{
    double angle = rotationVector.norm();
    if (angle == 0)
    {
        quaternion = Eigen::Quaterniond::Identity();
    }
    else
    {
        Eigen::Vector3d axis = rotationVector.normalized();
        quaternion = Eigen::Quaterniond(Eigen::AngleAxisd(angle, axis));
    }
}

Rotation3d::Rotation3d(radian_t roll, radian_t pitch, radian_t yaw)
    : quaternion(Eigen::AngleAxisd(yaw.value(), Eigen::Vector3d::UnitZ()) *
                 Eigen::AngleAxisd(pitch.value(), Eigen::Vector3d::UnitY()) *
                 Eigen::AngleAxisd(roll.value(), Eigen::Vector3d::UnitX())) {}

Rotation3d::Rotation3d(Rotation2d rotation)
    : quaternion(Eigen::AngleAxisd(rotation.value().value(), Eigen::Vector3d::UnitZ())) {}

Eigen::Quaterniond Rotation3d::getQuaternion() const
{
    return quaternion;
}

Eigen::Vector3d Rotation3d::axis() const
{
    Eigen::AngleAxisd angleAxis(quaternion);
    return angleAxis.axis();
}

radian_t Rotation3d::angle() const
{
    Eigen::AngleAxisd angleAxis(quaternion);
    return radian_t{angleAxis.angle()};
}

radian_t Rotation3d::x() const
{
    Eigen::Vector3d euler = quaternion.toRotationMatrix().eulerAngles(2, 1, 0);
    return radian_t{euler[2]};
}

radian_t Rotation3d::y() const
{
    Eigen::Vector3d euler = quaternion.toRotationMatrix().eulerAngles(2, 1, 0);
    return radian_t{euler[1]};
}

radian_t Rotation3d::z() const
{
    Eigen::Vector3d euler = quaternion.toRotationMatrix().eulerAngles(2, 1, 0);
    return radian_t{euler[0]};
}

Eigen::Vector3d Rotation3d::toEuler() const
{
    return quaternion.toRotationMatrix().eulerAngles(0, 1, 2);
}

Eigen::Vector3d Rotation3d::toVector() const
{
    Eigen::AngleAxisd angleAxis(quaternion);
    return angleAxis.angle() * angleAxis.axis();
}

Rotation2d Rotation3d::toRotation2d() const
{
    return Rotation2d{z()};
}

Rotation3d &Rotation3d::operator+=(const Rotation3d &other)
{
    quaternion *= other.quaternion;
    return *this;
}

Rotation3d &Rotation3d::operator-=(const Rotation3d &other)
{
    quaternion *= other.quaternion.inverse();
    return *this;
}

Rotation3d &Rotation3d::operator*=(const double &scalar)
{
    quaternion = Eigen::Quaterniond::Identity().slerp(scalar, quaternion);
    return *this;
}

Rotation3d &Rotation3d::operator/=(const double &scalar)
{
    return *this *= (1.0 / scalar);
}

Rotation3d Rotation3d::operator-() const
{
    return Rotation3d(quaternion.inverse());
}

bool operator==(const Rotation3d &a, const Rotation3d &b)
{
    return a.quaternion == b.quaternion;
}

Rotation3d operator+(const Rotation3d &a, const Rotation3d &b)
{
    Rotation3d res = a;
    res += b;
    return res;
}

Rotation3d operator-(const Rotation3d &a, const Rotation3d &b)
{
    Rotation3d res = a;
    res -= b;
    return res;
}

Rotation3d operator*(const double &a, const Rotation3d &b)
{
    Rotation3d res = b;
    res *= a;
    return res;
}

Rotation3d operator*(const Rotation3d &a, const double &b)
{
    Rotation3d res = a;
    res *= b;
    return res;
}

Rotation3d operator/(const double &a, const Rotation3d &b)
{
    Rotation3d res = b;
    res /= a;
    return res;
}

Rotation3d operator/(const Rotation3d &a, const double &b)
{
    Rotation3d res = a;
    res /= b;
    return res;
}