#include "math/geometry/Pose3d.h"

#include "Eigen/Dense"

using namespace units::length;
using namespace units::angle;
using namespace units::literals;

Pose3d::Pose3d() : translation(), rotation() {}

Pose3d::Pose3d(Pose2d pose)
    : translation(pose.getTranslation()), rotation(Rotation3d(pose.getRotation())) {}

Pose3d::Pose3d(meter_t x, meter_t y, meter_t z, Rotation3d rotation)
    : translation(x, y, z), rotation(rotation) {}

Pose3d::Pose3d(Translation3d translation, Rotation3d rotation)
    : translation(translation), rotation(rotation) {}

meter_t Pose3d::getX() const
{
    return translation.getX();
}

meter_t Pose3d::getY() const
{
    return translation.getY();
}

meter_t Pose3d::getZ() const
{
    return translation.getZ();
}

Rotation3d Pose3d::getRotation() const
{
    return rotation;
}

Translation3d Pose3d::getTranslation() const
{
    return translation;
}

Pose3d &Pose3d::setX(meter_t x)
{
    translation = Translation3d(x, translation.getY(), translation.getZ());
    return *this;
}

Pose3d &Pose3d::setY(meter_t y)
{
    translation = Translation3d(translation.getX(), y, translation.getZ());
    return *this;
}

Pose3d &Pose3d::setZ(meter_t z)
{
    translation = Translation3d(translation.getX(), translation.getY(), z);
    return *this;
}

Pose3d &Pose3d::setTranslation(Translation3d _translation)
{
    translation = _translation;
    return *this;
}

Pose3d &Pose3d::setRotation(Rotation3d _rotation)
{
    rotation = _rotation;
    return *this;
}

Pose3d &Pose3d::setPose(meter_t x, meter_t y, meter_t z, Rotation3d rotation)
{
    translation = Translation3d(x, y, z);
    rotation = rotation;
    return *this;
}

Pose3d &Pose3d::setPose(Translation3d _translation, Rotation3d _rotation)
{
    translation = _translation;
    rotation = _rotation;
    return *this;
}

// from wpilib
Pose3d Pose3d::exp(Twist3d twist) const
{
    Eigen::Vector3d u{{twist.dx.value(), twist.dy.value(), twist.dz.value()}};
    Eigen::Vector3d rvec{{twist.rx.value(), twist.ry.value(), twist.rz.value()}};
    Eigen::Matrix3d omega{
        {0.0, -rvec(2), rvec(1)}, {rvec(2), 0.0, -rvec(0)}, {-rvec(1), rvec(0), 0.0}};
    Eigen::Matrix3d omegaSq = omega * omega;
    double theta = rvec.norm();
    double thetaSq = theta * theta;

    double A;
    double B;
    double C;
    if (std::abs(theta) < 1E-7)
    {
        // Taylor Expansions around θ = 0
        // A = 1/1! - θ²/3! + θ⁴/5!
        // B = 1/2! - θ²/4! + θ⁴/6!
        // C = 1/3! - θ²/5! + θ⁴/7!
        // sources:
        // A:
        // https://www.wolframalpha.com/input?i2d=true&i=series+expansion+of+Divide%5Bsin%5C%2840%29x%5C%2841%29%2Cx%5D+at+x%3D0
        // B:
        // https://www.wolframalpha.com/input?i2d=true&i=series+expansion+of+Divide%5B1-cos%5C%2840%29x%5C%2841%29%2CPower%5Bx%2C2%5D%5D+at+x%3D0
        // C:
        // https://www.wolframalpha.com/input?i2d=true&i=series+expansion+of+Divide%5B1-Divide%5Bsin%5C%2840%29x%5C%2841%29%2Cx%5D%2CPower%5Bx%2C2%5D%5D+at+x%3D0
        A = 1 - thetaSq / 6 + thetaSq * thetaSq / 120;
        B = 1 / 2.0 - thetaSq / 24 + thetaSq * thetaSq / 720;
        C = 1 / 6.0 - thetaSq / 120 + thetaSq * thetaSq / 5040;
    }
    else
    {
        // A = sinθ/θ
        // B = (1 - cosθ)/θ²
        // C = (1 - A)/θ²
        A = std::sin(theta) / theta;
        B = (1 - std::cos(theta)) / thetaSq;
        C = (1 - A) / thetaSq;
    }

    Eigen::Matrix3d R = Eigen::Matrix3d::Identity() + A * omega + B * omegaSq;
    Eigen::Matrix3d V = Eigen::Matrix3d::Identity() + B * omega + C * omegaSq;

    Eigen::Vector3d translation_component = V * u;

    const Transform3d transform{
        Translation3d{meter_t{translation_component(0)}, meter_t{translation_component(1)},
                      meter_t{translation_component(2)}},
        Rotation3d{R}};

    Pose3d newPose = *this;
    newPose += transform;
    return newPose;
}

// from wpilib
Twist3d Pose3d::log(Pose3d end) const
{
    Transform3d transform{*this, end};

    Eigen::Vector3d u{
        {transform.getX().value(), transform.getY().value(), transform.getZ().value()}};
    Eigen::Vector3d rvec = transform.getRotation().toVector();
    Eigen::Matrix3d omega{
        {0.0, -rvec(2), rvec(1)}, {rvec(2), 0.0, -rvec(0)}, {-rvec(1), rvec(0), 0.0}};
    Eigen::Matrix3d omegaSq = omega * omega;
    double theta = rvec.norm();
    double thetaSq = theta * theta;

    double C;
    if (std::abs(theta) < 1E-7)
    {
        // Taylor Expansions around θ = 0
        // A = 1/1! - θ²/3! + θ⁴/5!
        // B = 1/2! - θ²/4! + θ⁴/6!
        // C = 1/6 * (1/2 + θ²/5! + θ⁴/7!)
        // sources:
        // A:
        // https://www.wolframalpha.com/input?i2d=true&i=series+expansion+of+Divide%5Bsin%5C%2840%29x%5C%2841%29%2Cx%5D+at+x%3D0
        // B:
        // https://www.wolframalpha.com/input?i2d=true&i=series+expansion+of+Divide%5B1-cos%5C%2840%29x%5C%2841%29%2CPower%5Bx%2C2%5D%5D+at+x%3D0
        // C:
        // https://www.wolframalpha.com/input?i2d=true&i=series+expansion+of+Divide%5B1-Divide%5BDivide%5Bsin%5C%2840%29x%5C%2841%29%2Cx%5D%2C2Divide%5B1-cos%5C%2840%29x%5C%2841%29%2CPower%5Bx%2C2%5D%5D%5D%2CPower%5Bx%2C2%5D%5D+at+x%3D0
        C = 1 / 12.0 + thetaSq / 720 + thetaSq * thetaSq / 30240;
    }
    else
    {
        // A = sinθ/θ
        // B = (1 - cosθ)/θ²
        // C = (1 - A/(2B))/θ²
        double A = std::sin(theta) / theta;
        double B = (1 - std::cos(theta)) / thetaSq;
        C = (1 - A / (2 * B)) / thetaSq;
    }

    Eigen::Matrix3d V_inv = Eigen::Matrix3d::Identity() - 0.5 * omega + C * omegaSq;

    Eigen::Vector3d translation_component = V_inv * u;

    return Twist3d{meter_t{translation_component(0)},
                   meter_t{translation_component(1)},
                   meter_t{translation_component(2)},
                   radian_t{rvec(0)},
                   radian_t{rvec(1)},
                   radian_t{rvec(2)}};
}

Pose3d Pose3d::relativeTo(Pose3d other) const
{
    Transform3d transform(other, *this);
    return Pose3d(transform.getTranslation(), transform.getRotation());
}

Pose2d Pose3d::toPose2d() const
{
    return Pose2d(translation.toTranslation2d(), rotation.toRotation2d());
}

Pose3d &Pose3d::operator+=(const Transform3d &transform)
{
    this->translation += transform.getTranslation().rotateBy(this->rotation);
    this->rotation += transform.getRotation();
    return *this;
}

Pose3d &Pose3d::operator-=(const Transform3d &transform)
{
    this->translation += (-transform).getTranslation().rotateBy(this->rotation);
    this->rotation += transform.getRotation();
    return *this;
}

bool operator==(const Pose3d &a, const Pose3d &b)
{
    return (a.translation == b.translation && a.rotation == b.rotation);
}

Pose3d operator+(const Pose3d &a, Transform3d &b)
{
    Pose3d res = a;
    res += b;
    return res;
}

Pose3d operator-(const Pose3d &a, Transform3d &b)
{
    Pose3d res = a;
    res -= b;
    return res;
}

Pose3d Pose3d::interpolate(const Pose3d &a, const Pose3d &b, double t)
{
    Twist3d twist = a.log(b);
    Twist3d scaledTwist = twist * t;
    return a.exp(scaledTwist);
}