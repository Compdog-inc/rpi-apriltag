#include "math/geometry/Transform2d.h"

#include "math/geometry/Pose2d.h"

using namespace units::length;
using namespace units::angle;
using namespace units::literals;

Transform2d::Transform2d() : translation(), rotation(0_rad) {}

Transform2d::Transform2d(Translation2d _translation, Rotation2d _rotation)
    : translation(_translation), rotation(_rotation) {};

Transform2d::Transform2d(Pose2d initial, Pose2d final)
{
    translation =
        (final.getTranslation() - initial.getTranslation()).rotateBy(-initial.getRotation());
    rotation = final.getRotation() - initial.getRotation();
}

meter_t Transform2d::getX() const
{
    return translation.getX();
}

meter_t Transform2d::getY() const
{
    return translation.getY();
}

Rotation2d Transform2d::getRotation() const
{
    return rotation;
}

Translation2d Transform2d::getTranslation() const
{
    return translation;
}

Transform2d &Transform2d::operator+=(const Transform2d &other)
{
    Pose2d pose(0_m, 0_m, 0_rad);
    pose += *this;
    pose += other;
    this->translation = pose.getTranslation();
    this->rotation = pose.getRotation();
    return *this;
}

Transform2d &Transform2d::operator-=(const Transform2d &other)
{
    Pose2d pose(0_m, 0_m, 0_rad);
    pose += *this;
    pose -= other;
    this->translation = pose.getTranslation();
    this->rotation = pose.getRotation();
    return *this;
}

Transform2d &Transform2d::operator*=(const double &scalar)
{
    this->translation *= scalar;
    return *this;
}

Transform2d &Transform2d::operator/=(const double &scalar)
{
    this->rotation *= scalar;
    return *this;
}

Transform2d Transform2d::operator-() const
{
    return Transform2d(-translation.rotateBy(-rotation), -rotation);
}

bool operator==(const Transform2d &a, const Transform2d &b)
{
    return a.getTranslation() == b.getTranslation() && a.getRotation() == b.getRotation();
}

Transform2d operator+(const Transform2d &a, const Transform2d &b)
{
    Transform2d res = a;
    res += b;
    return res;
}

Transform2d operator-(const Transform2d &a, const Transform2d &b)
{
    Transform2d res = a;
    res -= b;
    return res;
}

Transform2d operator*(const double &a, const Transform2d &b)
{
    Transform2d res = b;
    res *= a;
    return res;
}
Transform2d operator*(const Transform2d &a, const double &b)
{
    Transform2d res = a;
    res *= b;
    return res;
}
Transform2d operator/(const double &a, const Transform2d &b)
{
    Transform2d res = b;
    res /= a;
    return res;
}
Transform2d operator/(const Transform2d &a, const double &b)
{
    Transform2d res = a;
    res /= b;
    return res;
}