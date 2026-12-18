#include "math/geometry/Transform3d.h"

#include "math/geometry/Pose3d.h"

using namespace units::length;
using namespace units::angle;
using namespace units::literals;

Transform3d::Transform3d() : translation(), rotation() {}

Transform3d::Transform3d(Translation3d _translation, Rotation3d _rotation)
    : translation(_translation), rotation(_rotation) {};

Transform3d::Transform3d(Pose3d initial, Pose3d final)
{
    translation =
        (final.getTranslation() - initial.getTranslation()).rotateBy(-initial.getRotation());
    rotation = -initial.getRotation() + final.getRotation();
}

meter_t Transform3d::getX() const
{
    return translation.getX();
}

meter_t Transform3d::getY() const
{
    return translation.getY();
}

meter_t Transform3d::getZ() const
{
    return translation.getZ();
}

Rotation3d Transform3d::getRotation() const
{
    return rotation;
}

Translation3d Transform3d::getTranslation() const
{
    return translation;
}

Transform3d &Transform3d::operator+=(const Transform3d &other)
{
    Pose3d pose{};
    pose += *this;
    pose += other;
    this->translation = pose.getTranslation();
    this->rotation = pose.getRotation();
    return *this;
}

Transform3d &Transform3d::operator-=(const Transform3d &other)
{
    Pose3d pose{};
    pose += *this;
    pose -= other;
    this->translation = pose.getTranslation();
    this->rotation = pose.getRotation();
    return *this;
}

Transform3d &Transform3d::operator*=(const double &scalar)
{
    this->translation *= scalar;
    return *this;
}

Transform3d &Transform3d::operator/=(const double &scalar)
{
    this->rotation *= scalar;
    return *this;
}

Transform3d Transform3d::operator-() const
{
    return Transform3d(-translation.rotateBy(-rotation), -rotation);
}

bool operator==(const Transform3d &a, const Transform3d &b)
{
    return a.getTranslation() == b.getTranslation() && a.getRotation() == b.getRotation();
}

Transform3d operator+(const Transform3d &a, const Transform3d &b)
{
    Transform3d res = a;
    res += b;
    return res;
}

Transform3d operator-(const Transform3d &a, const Transform3d &b)
{
    Transform3d res = a;
    res -= b;
    return res;
}

Transform3d operator*(const double &a, const Transform3d &b)
{
    Transform3d res = b;
    res *= a;
    return res;
}
Transform3d operator*(const Transform3d &a, const double &b)
{
    Transform3d res = a;
    res *= b;
    return res;
}
Transform3d operator/(const double &a, const Transform3d &b)
{
    Transform3d res = b;
    res /= a;
    return res;
}
Transform3d operator/(const Transform3d &a, const double &b)
{
    Transform3d res = a;
    res /= b;
    return res;
}