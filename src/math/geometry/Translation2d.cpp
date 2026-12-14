#include "math/geometry/Translation2d.h"

using namespace units::length;
using namespace units::literals;

Translation2d::Translation2d() : x(0_m), y(0_m) {}

Translation2d::Translation2d(meter_t _x, meter_t _y) : x(_x), y(_y) {}

Translation2d::Translation2d(meter_t r, Rotation2d theta)
    : x(r * theta.cos()), y(r * theta.sin()) {}

meter_t Translation2d::getX() const
{
    return x;
}

meter_t Translation2d::getY() const
{
    return y;
}

Translation2d Translation2d::rotateBy(Rotation2d theta) const
{
    return Translation2d(x * theta.cos() + y * -theta.sin(), x * theta.sin() + y * theta.cos());
}

meter_t Translation2d::magnitude() const
{
    return units::math::sqrt(units::math::pow<2>(x) + units::math::pow<2>(y));
}

Translation2d &Translation2d::operator+=(const Translation2d &other)
{
    x += other.getX();
    y += other.getY();
    return *this;
}

Translation2d &Translation2d::operator-=(const Translation2d &other)
{
    x -= other.getX();
    y -= other.getY();
    return *this;
}

Translation2d &Translation2d::operator*=(const double &scalar)
{
    x *= scalar;
    y *= scalar;
    return *this;
}

Translation2d &Translation2d::operator/=(const double &scalar)
{
    x /= scalar;
    y /= scalar;
    return *this;
}

Translation2d Translation2d::operator-() const
{
    return Translation2d(-x, -y);
}

bool operator==(const Translation2d &a, const Translation2d &b)
{
    return (a.x == b.x) && (a.y == b.y);
}

Translation2d operator+(const Translation2d &a, const Translation2d &b)
{
    Translation2d result = a;
    result += b;
    return result;
}

Translation2d operator-(const Translation2d &a, const Translation2d &b)
{
    Translation2d result = a;
    result -= b;
    return result;
}

Translation2d operator*(const double &a, const Translation2d &b)
{
    Translation2d result = b;
    result *= a;
    return result;
}

Translation2d operator*(const Translation2d &a, const double &b)
{
    Translation2d result = a;
    result *= b;
    return result;
}

Translation2d operator/(const double &a, const Translation2d &b)
{
    Translation2d result = b;
    result /= a;
    return result;
}

Translation2d operator/(const Translation2d &a, const double &b)
{
    Translation2d result = a;
    result /= b;
    return result;
}

double Translation2d::getDistance(Translation2d other) const
{
    return std::hypot((other.getX() - x).value(), (other.getY() - y).value());
}