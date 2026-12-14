#include "math/geometry/Pose2d.h"

#include "Eigen/Dense"

using namespace units::length;
using namespace units::angle;
using namespace units::literals;

Pose2d::Pose2d() : translation(), rotation(0_rad) {}

Pose2d::Pose2d(meter_t x, meter_t y, radian_t theta) : translation(x, y), rotation(theta) {}

Pose2d::Pose2d(Translation2d _translation, Rotation2d _rotation)
    : translation(_translation), rotation(_rotation) {};

meter_t Pose2d::getX() const
{
    return translation.getX();
}

meter_t Pose2d::getY() const
{
    return translation.getY();
}

Rotation2d Pose2d::getRotation() const
{
    return rotation;
}

Translation2d Pose2d::getTranslation() const
{
    return translation;
}

Pose2d &Pose2d::setX(meter_t x)
{
    translation = Translation2d(x, translation.getY());
    return *this;
}

Pose2d &Pose2d::setY(meter_t y)
{
    translation = Translation2d(translation.getX(), y);
    return *this;
}

Pose2d &Pose2d::setTranslation(Translation2d _translation)
{
    translation = _translation;
    return *this;
}

Pose2d &Pose2d::setRotation(Rotation2d _rotation)
{
    rotation = _rotation;
    return *this;
}

Pose2d &Pose2d::setPose(meter_t x, meter_t y, radian_t theta)
{
    translation = Translation2d(x, y);
    rotation = Rotation2d(theta);
    return *this;
}

Pose2d &Pose2d::setPose(Translation2d _translation, Rotation2d _rotation)
{
    translation = _translation;
    rotation = _rotation;
    return *this;
}

Pose2d &Pose2d::setTheta(radian_t theta)
{
    rotation = Rotation2d(theta);
    return *this;
}

Pose2d Pose2d::exp(Twist2d twist) const
{
    // Cast to double for use with eigen
    Eigen::Vector3d pose(getX().to<double>(), getY().to<double>(), rotation.value().to<double>());

    double dx = twist.dx.to<double>();
    double dy = twist.dy.to<double>();
    double dtheta = twist.dtheta.to<double>();

    Eigen::Vector3d twistVec(dx, dy, dtheta);

    // Integrated dtheta matrix, for very small theta values just use I
    Eigen::Matrix3d mat;

    if (dtheta < 1e-5)
    {
        mat = Eigen::Matrix3d::Identity();
    }
    else
    {
        mat = Eigen::Matrix3d({{std::sin(dtheta) / dtheta, (std::cos(dtheta) - 1) / dtheta, 0},
                               {(1 - std::cos(dtheta)) / dtheta, std::sin(dtheta) / dtheta, 0},
                               {0, 0, 1}});
    }

    auto rot =
        Eigen::AngleAxisd((double)rotation.value(), Eigen::Vector3d(0, 0, 1)).toRotationMatrix();
    Eigen::Vector3d end_pose = rot * (mat * twistVec) + pose;

    return Pose2d(meter_t(end_pose[0]), meter_t(end_pose[1]), radian_t(end_pose[2]));
}

// TODO: verify implementation works (stolen from wpilib) or better yet write a more understandable
// one
Twist2d Pose2d::log(Pose2d end) const
{
    const auto transform = end.relativeTo(*this);
    double dtheta = transform.getRotation().value().to<double>();
    auto cos_minus_once = std::cos(dtheta) - 1;

    double half_theta_by_tan_of_half_dtheta;
    if (abs(cos_minus_once) < 1e-9)
    {
        half_theta_by_tan_of_half_dtheta = 1.0 - 1.0 / 12.0 * dtheta * dtheta;
    }
    else
    {
        half_theta_by_tan_of_half_dtheta =
            -(dtheta / 2.0 * transform.getRotation().sin()) / cos_minus_once;
    }

    Translation2d translation_part =
        transform.getTranslation().rotateBy(Rotation2d(
            (meter_t)half_theta_by_tan_of_half_dtheta,
            (meter_t)(-1 * (dtheta /
                            2.0)))) // TODO was (radian_t) std::atan2(-dtheta / 2,
                                    // half_theta_by_tan_of_half_dtheta), wpilib did it this way
        * std::sqrt(std::pow(dtheta / 2.0, 2) + std::pow(half_theta_by_tan_of_half_dtheta, 2));

    return Twist2d(translation_part.getX(), translation_part.getY(), radian_t(dtheta));
}

Pose2d Pose2d::relativeTo(Pose2d other) const
{
    Transform2d transform(other, *this);
    return Pose2d(transform.getTranslation(), transform.getRotation());
}

Pose2d &Pose2d::operator+=(const Transform2d &transform)
{
    this->translation += transform.getTranslation().rotateBy(this->rotation);
    this->rotation += transform.getRotation();
    return *this;
}

Pose2d &Pose2d::operator-=(const Transform2d &transform)
{
    this->translation += (-transform).getTranslation().rotateBy(this->rotation);
    this->rotation += transform.getRotation();
    return *this;
}

bool operator==(const Pose2d &a, const Pose2d &b)
{
    return (a.translation == b.translation && a.rotation == b.rotation);
}

Pose2d operator+(const Pose2d &a, Transform2d &b)
{
    Pose2d res = a;
    res += b;
    return res;
}
Pose2d operator-(const Pose2d &a, Transform2d &b)
{
    Pose2d res = a;
    res -= b;
    return res;
}

Pose2d Pose2d::interpolate(const Pose2d &a, const Pose2d &b, double t)
{
    Twist2d twist = a.log(b);
    Twist2d scaledTwist = twist * t;
    return a.exp(scaledTwist);
}