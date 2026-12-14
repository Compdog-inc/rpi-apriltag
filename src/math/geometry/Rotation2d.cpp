#include "math/geometry/Rotation2d.h"

#include <math.h>

using namespace units::length;
using namespace units::angle;
using namespace units::literals;

Rotation2d::Rotation2d() : theta(0_rad) {}

Rotation2d::Rotation2d(radian_t _theta) : theta(_theta) {}

Rotation2d::Rotation2d(meter_t x, meter_t y) : theta(units::math::atan2(y, x)) {}

radian_t Rotation2d::value() const
{
    return (radian_t)std::remainder(theta.to<double>(), 2 * M_PI);
}

double Rotation2d::cos() const
{
    return units::math::cos(theta);
}

double Rotation2d::sin() const
{
    return units::math::sin(theta);
}

double Rotation2d::tan() const
{
    return units::math::tan(theta);
}

Rotation2d &Rotation2d::operator+=(const Rotation2d &other)
{
    theta += other.theta;
    return *this;
}

Rotation2d &Rotation2d::operator-=(const Rotation2d &other)
{
    theta -= other.theta;
    return *this;
}

Rotation2d &Rotation2d::operator*=(const double &scalar)
{
    theta *= scalar;
    return *this;
}

Rotation2d &Rotation2d::operator/=(const double &scalar)
{
    theta /= scalar;
    return *this;
}

Rotation2d Rotation2d::operator-() const
{
    return Rotation2d(-theta);
}

bool operator==(const Rotation2d &a, const Rotation2d &b)
{
    return a.value() == b.value();
}

Rotation2d operator+(const Rotation2d &a, const Rotation2d &b)
{
    Rotation2d res = a;
    res += b;
    return res;
}

Rotation2d operator-(const Rotation2d &a, const Rotation2d &b)
{
    Rotation2d res = a;
    res -= b;
    return res;
}

Rotation2d operator*(const double &a, const Rotation2d &b)
{
    Rotation2d res = b;
    res *= a;
    return res;
}

Rotation2d operator*(const Rotation2d &a, const double &b)
{
    Rotation2d res = a;
    res *= b;
    return res;
}

Rotation2d operator/(const double &a, const Rotation2d &b)
{
    Rotation2d res = b;
    res /= a;
    return res;
}

Rotation2d operator/(const Rotation2d &a, const double &b)
{
    Rotation2d res = a;
    res /= b;
    return res;
}

Rotation2d Rotation2d::interpolate(const Rotation2d &a, const Rotation2d &b, double t)
{
    double delta = std::remainder(b.value().to<double>() - a.value().to<double>(), 2 * M_PI);
    return Rotation2d(a.value() + radian_t(delta * t));
}