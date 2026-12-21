#pragma once

#include <array>
#include <optional>

#include <Eigen/Core>

class AdaptivePoseAxis
{
public:
    void initialize(double position, double standardDeviation, bool angular);
    void predict(double elapsed, double evidenceDeviation, bool angular);
    double innovationDistance(double measurement, double variance, bool angular) const;
    void correct(double measurement, double variance, double evidenceVariance, bool angular,
                 bool limitPositionGain = false);
    void setVelocity(double velocity);
    void correctVelocity(double velocity, double variance);
    double position(double dt, bool angular) const;

private:
    struct Model
    {
        Eigen::Vector2d state = Eigen::Vector2d::Zero();
        Eigen::Matrix2d covariance = Eigen::Matrix2d::Identity();
        double probability = 0.5;
    };

    std::array<Model, 2> models;
    double predictionInterval = 0.0;
    std::optional<double> lastMeasurement;
    double lastDelta = 0.0;
};
