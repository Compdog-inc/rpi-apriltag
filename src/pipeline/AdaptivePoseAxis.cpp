#include "pipeline/AdaptivePoseAxis.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

namespace
{
    double difference(double a, double b, bool angular)
    {
        const double value = a - b;
        return angular ? std::remainder(value, 2.0 * std::numbers::pi) : value;
    }
}

void AdaptivePoseAxis::initialize(double position, double standardDeviation, bool angular)
{
    predictionInterval = 0.0;
    lastMeasurement = position;
    lastDelta = 0.0;
    for (auto &model : models)
    {
        model.state << position, 0.0;
        model.covariance.setZero();
        model.covariance(0, 0) = standardDeviation * standardDeviation;
        model.covariance(1, 1) = angular ? 4.0 : 1.0;
    }
    models[0].probability = 0.98;
    models[1].probability = 0.02;
}

void AdaptivePoseAxis::predict(double elapsed, double evidenceDeviation, bool angular)
{
    predictionInterval = elapsed;
    const double dt = std::min(elapsed, 1.0);
    const double velocity = models[0].probability * models[0].state[1] +
                            models[1].probability * models[1].state[1];
    double velocityVariance = 0.0;
    for (const auto &model : models)
        velocityVariance += model.probability *
            (model.covariance(1, 1) + std::pow(model.state[1] - velocity, 2));
    const double speedUncertainty = std::hypot(std::sqrt(velocityVariance),
                                                evidenceDeviation / (angular ? 1.0 : 0.5));
    const double confidentSpeed = std::max(0.0, std::abs(velocity) - 2.0 * speedUncertainty);
    const double moving = std::clamp(confidentSpeed / (angular ? 0.5 : 0.3), 0.0, 1.0);
    const double toMoving = -std::expm1(-(0.05 + 8.0 * moving) * dt);
    const double toQuiet = -std::expm1(-(3.0 - 2.9 * moving) * dt);
    const double transition[2][2] = {{1.0 - toMoving, toMoving}, {toQuiet, 1.0 - toQuiet}};
    // Mix quiet and maneuvering Kalman models before predicting each hypothesis.
    const auto previous = models;
    Eigen::Matrix2d motion;
    motion << 1.0, dt, 0.0, 1.0;
    Eigen::Matrix2d processNoise;
    processNoise << dt * dt * dt / 3.0, dt * dt / 2.0,
                    dt * dt / 2.0, dt;
    for (size_t j = 0; j < models.size(); ++j)
    {
        auto &model = models[j];
        model.probability = previous[0].probability * transition[0][j] +
                            previous[1].probability * transition[1][j];
        const double weight = previous[1].probability * transition[1][j] / model.probability;
        model.state[0] = previous[0].state[0] +
                         weight * difference(previous[1].state[0], previous[0].state[0], angular);
        model.state[1] = (1.0 - weight) * previous[0].state[1] + weight * previous[1].state[1];
        model.covariance.setZero();
        for (size_t i = 0; i < previous.size(); ++i)
        {
            Eigen::Vector2d delta = previous[i].state - model.state;
            delta[0] = difference(previous[i].state[0], model.state[0], angular);
            const double w = i == 0 ? 1.0 - weight : weight;
            model.covariance += w * (previous[i].covariance + delta * delta.transpose());
        }
        if (elapsed > 0.15)
            model.state[1] *= std::exp(-2.0 * (elapsed - 0.15));
        if (elapsed > 1.0)
            model.state[1] = 0.0;
        const double spectralDensity = j == 0 ? (angular ? 0.0001 : 0.00005)
                                               : (angular ? 16.0 : 8.0);
        model.state = motion * model.state;
        model.covariance = motion * model.covariance * motion.transpose() +
                           spectralDensity * processNoise;
        if (elapsed > 1.0)
            model.covariance(0, 0) += (elapsed - 1.0) * (angular ? 0.5 : 0.25);
    }
}

double AdaptivePoseAxis::innovationDistance(double measurement, double variance, bool angular) const
{
    double best = std::numeric_limits<double>::infinity();
    for (const auto &model : models)
    {
        const double residual = difference(measurement, model.state[0], angular);
        best = std::min(best, residual * residual / (model.covariance(0, 0) + variance));
    }
    return best;
}

void AdaptivePoseAxis::correct(double measurement, double variance, double evidenceVariance, bool angular,
                               bool limitPositionGain)
{
    bool accelerating = false, braking = false;
    double trendVelocity = 0.0;
    if (limitPositionGain && predictionInterval >= 0.075 && predictionInterval < 0.15 && lastMeasurement)
    {
        const double delta = difference(measurement, *lastMeasurement, angular);
        const double threshold = std::max(0.01, 1.5 * std::sqrt(variance));
        accelerating = std::abs(delta) >= threshold && std::abs(lastDelta) >= threshold &&
                       std::signbit(delta) == std::signbit(lastDelta);
        braking = std::abs(delta) < threshold && std::abs(lastDelta) >= threshold;
        if (accelerating)
            trendVelocity = delta / predictionInterval;
        lastDelta = delta;
    }
    if (limitPositionGain)
        lastMeasurement = measurement;
    std::array<double, 2> logWeights;
    for (size_t i = 0; i < models.size(); ++i)
    {
        auto &model = models[i];
        const double residual = difference(measurement, model.state[0], angular);
        const double innovationVariance = model.covariance(0, 0) + variance;
        const double evidence = model.covariance(0, 0) + evidenceVariance;
        logWeights[i] = std::log(model.probability) -
                        0.5 * (std::log(evidence) + residual * residual / evidence);
        Eigen::Vector2d gain = model.covariance.col(0) / innovationVariance;
        const double positionLimit = limitPositionGain && predictionInterval > 0.0 &&
            predictionInterval < 0.05 && evidenceVariance > variance * 1.5 ? 0.65 : 1.0;
        if (gain[0] > positionLimit)
        {
            gain *= positionLimit / gain[0];
        }
        if (predictionInterval > 0.15)
        {
            const double velocityLimit = 1.0 / predictionInterval;
            if (std::abs(gain[1]) > velocityLimit)
                gain[1] = std::copysign(velocityLimit, gain[1]);
        }
        model.state += gain * residual;
        Eigen::Matrix2d correction = Eigen::Matrix2d::Identity();
        correction.col(0) -= gain;
        model.covariance = correction * model.covariance * correction.transpose() +
                           variance * gain * gain.transpose();
        if (angular)
            model.state[0] = std::remainder(model.state[0], 2.0 * std::numbers::pi);
    }
    const double maximum = std::max(logWeights[0], logWeights[1]);
    const double first = std::exp(logWeights[0] - maximum);
    const double second = std::exp(logWeights[1] - maximum);
    models[0].probability = first / (first + second);
    models[1].probability = second / (first + second);
    if (accelerating)
    {
        models[1].probability = std::max(models[1].probability, 0.8);
        models[0].probability = 1.0 - models[1].probability;
        models[1].state[1] = 0.5 * (models[1].state[1] + trendVelocity);
    }
    else if (braking)
    {
        models[1].probability = std::min(models[1].probability, 0.35);
        models[0].probability = 1.0 - models[1].probability;
        models[1].state[1] *= 0.5;
    }
}

void AdaptivePoseAxis::setVelocity(double velocity)
{
    for (auto &model : models)
        model.state[1] = velocity;
}

void AdaptivePoseAxis::correctVelocity(double velocity, double variance)
{
    for (auto &model : models)
    {
        const Eigen::Vector2d gain = model.covariance.col(1) / (model.covariance(1, 1) + variance);
        model.state += gain * (velocity - model.state[1]);
        Eigen::Matrix2d correction = Eigen::Matrix2d::Identity();
        correction.col(1) -= gain;
        model.covariance = correction * model.covariance * correction.transpose() +
                           variance * gain * gain.transpose();
    }
}

double AdaptivePoseAxis::position(double dt, bool angular) const
{
    const double first = models[0].state[0] + dt * models[0].state[1];
    const double second = models[1].state[0] + dt * models[1].state[1];
    const double value = first + models[1].probability * difference(second, first, angular);
    return angular ? std::remainder(value, 2.0 * std::numbers::pi) : value;
}
