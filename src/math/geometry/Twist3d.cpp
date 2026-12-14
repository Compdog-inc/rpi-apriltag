#include "math/geometry/Twist3d.h"

using namespace units::length;
using namespace units::angle;
using namespace units::literals;

Twist3d::Twist3d() : dx(0_m), dy(0_m), dz(0_m), rx(0_rad), ry(0_rad), rz(0_rad) {}

Twist3d::Twist3d(meter_t _dx, meter_t _dy, meter_t _dz, radian_t _rx, radian_t _ry, radian_t _rz)
    : dx(_dx), dy(_dy), dz(_dz), rx(_rx), ry(_ry), rz(_rz) {}

Twist3d &Twist3d::operator*=(const double &scalar)
{
    dx *= scalar;
    dy *= scalar;
    dz *= scalar;
    rx *= scalar;
    ry *= scalar;
    rz *= scalar;
    return *this;
}

Twist3d &Twist3d::operator/=(const double &scalar)
{
    dx /= scalar;
    dy /= scalar;
    dz /= scalar;
    rx /= scalar;
    ry /= scalar;
    rz /= scalar;
    return *this;
}

bool operator==(const Twist3d &a, const Twist3d &b)
{
    return a.dx == b.dx && a.dy == b.dy && a.dz == b.dz && a.rx == b.rx && a.ry == b.ry &&
           a.rz == b.rz;
}

Twist3d operator*(const double &a, const Twist3d &b)
{
    Twist3d result = b;
    result *= a;
    return result;
}

Twist3d operator*(const Twist3d &a, const double &b)
{
    Twist3d result = a;
    result *= b;
    return result;
}

Twist3d operator/(const double &a, const Twist3d &b)
{
    Twist3d result = b;
    result /= a;
    return result;
}

Twist3d operator/(const Twist3d &a, const double &b)
{
    Twist3d result = a;
    result /= b;
    return result;
}