#include "math/geometry/Translation3d.h"

using namespace units::length;
using namespace units::literals;

Translation3d::Translation3d() : x(0_m), y(0_m), z(0_m) {}

Translation3d::Translation3d(Translation2d translation)
    : x(translation.getX()), y(translation.getY()), z(0_m) {}

Translation3d::Translation3d(Eigen::Vector3d translationVector)
    : x(meter_t{translationVector.x()}),
      y(meter_t{translationVector.y()}),
      z(meter_t{translationVector.z()}) {}

Translation3d::Translation3d(meter_t _x, meter_t _y, meter_t _z) : x(_x), y(_y), z(_z) {}

Translation3d::Translation3d(meter_t r, Rotation3d angle)
{
    Translation3d d{r, 0_m, 0_m};
    Translation3d rotated = d.rotateBy(angle);
    x = rotated.getX();
    y = rotated.getY();
    z = rotated.getZ();
}

meter_t Translation3d::getX() const
{
    return x;
}

meter_t Translation3d::getY() const
{
    return y;
}

meter_t Translation3d::getZ() const
{
    return z;
}

Translation3d Translation3d::rotateBy(Rotation3d angle) const
{
    Eigen::Quaterniond q = angle.getQuaternion();
    Eigen::Vector3d v{x.to<double>(), y.to<double>(), z.to<double>()};

    Eigen::Vector3d rotated = q * v;

    return Translation3d{meter_t{rotated.x()}, meter_t{rotated.y()}, meter_t{rotated.z()}};
}

Translation3d Translation3d::rotateAround(Translation3d point, Rotation3d angle) const
{
    Translation3d translated = *this - point;
    Translation3d rotated = translated.rotateBy(angle);
    return rotated + point;
}

meter_t Translation3d::magnitude() const
{
    return units::math::sqrt(units::math::pow<2>(x) + units::math::pow<2>(y) +
                             units::math::pow<2>(z));
}

Eigen::Vector3d Translation3d::getVector() const
{
    return Eigen::Vector3d{x.to<double>(), y.to<double>(), z.to<double>()};
}

Translation2d Translation3d::toTranslation2d() const
{
    return Translation2d{x, y};
}

Translation3d &Translation3d::operator+=(const Translation3d &other)
{
    x += other.getX();
    y += other.getY();
    z += other.getZ();
    return *this;
}

Translation3d &Translation3d::operator-=(const Translation3d &other)
{
    x -= other.getX();
    y -= other.getY();
    z -= other.getZ();
    return *this;
}

Translation3d &Translation3d::operator*=(const double &scalar)
{
    x *= scalar;
    y *= scalar;
    z *= scalar;
    return *this;
}

Translation3d &Translation3d::operator/=(const double &scalar)
{
    x /= scalar;
    y /= scalar;
    z /= scalar;
    return *this;
}

Translation3d Translation3d::operator-() const
{
    return Translation3d(-x, -y, -z);
}

bool operator==(const Translation3d &a, const Translation3d &b)
{
    return (a.x == b.x) && (a.y == b.y) && (a.z == b.z);
}

Translation3d operator+(const Translation3d &a, const Translation3d &b)
{
    Translation3d result = a;
    result += b;
    return result;
}

Translation3d operator-(const Translation3d &a, const Translation3d &b)
{
    Translation3d result = a;
    result -= b;
    return result;
}

Translation3d operator*(const double &a, const Translation3d &b)
{
    Translation3d result = b;
    result *= a;
    return result;
}

Translation3d operator*(const Translation3d &a, const double &b)
{
    Translation3d result = a;
    result *= b;
    return result;
}

Translation3d operator/(const double &a, const Translation3d &b)
{
    Translation3d result = b;
    result /= a;
    return result;
}

Translation3d operator/(const Translation3d &a, const double &b)
{
    Translation3d result = a;
    result /= b;
    return result;
}

meter_t Translation3d::getDistance(Translation3d other)
{
    return meter_t{std::hypot((other.getX() - x).value(), (other.getY() - y).value(),
                              (other.getZ() - z).value())};
}