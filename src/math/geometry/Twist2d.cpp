#include "math/geometry/Twist2d.h"

using namespace units::length;
using namespace units::angle;
using namespace units::literals;

Twist2d::Twist2d() : dx(0_m), dy(0_m), dtheta(0_rad) {}

Twist2d::Twist2d(meter_t _dx, meter_t _dy, radian_t _dtheta) : dx(_dx), dy(_dy), dtheta(_dtheta) {}

Twist2d &Twist2d::operator*=(const double &scalar)
{
    dx *= scalar;
    dy *= scalar;
    dtheta *= scalar;
    return *this;
}

Twist2d &Twist2d::operator/=(const double &scalar)
{
    dx /= scalar;
    dy /= scalar;
    dtheta /= scalar;
    return *this;
}

bool operator==(const Twist2d &a, const Twist2d &b)
{
    return a.dx == b.dx && a.dy == b.dy && a.dtheta == b.dtheta;
}

Twist2d operator*(const double &a, const Twist2d &b)
{
    Twist2d result = b;
    result *= a;
    return result;
}

Twist2d operator*(const Twist2d &a, const double &b)
{
    Twist2d result = a;
    result *= b;
    return result;
}

Twist2d operator/(const double &a, const Twist2d &b)
{
    Twist2d result = b;
    result /= a;
    return result;
}

Twist2d operator/(const Twist2d &a, const double &b)
{
    Twist2d result = a;
    result /= b;
    return result;
}