#include <spdlog/sinks/null_sink.h>

#include <cmath>
#include <iostream>
#include <numbers>

#include "apriltag/ApriltagPoseEstimator.h"
#include "control/RobotLink.h"
#include "math/util/MathUtils.h"
#include "pipeline/PoseKalmanFilter.h"
#include "pipeline/PoseMeasurementNoise.h"
#include "pipeline/RobotPoseTracker.h"

class FakeSerialPort : public SerialPort {
public:
    bool open(const std::string&) override {
        opened = true;
        return true;
    }
    void close() override {
        opened = false;
    }
    bool isOpen() const override {
        return opened;
    }
    SerialIoResult read(uint8_t* data, size_t size) override {
        if (failRead) return {SerialIoResult::Status::Error};
        const size_t count = std::min({size, incoming.size(), size_t{3}});
        if (!count) return {SerialIoResult::Status::WouldBlock};
        std::copy_n(incoming.begin(), count, data);
        incoming.erase(incoming.begin(), incoming.begin() + count);
        return {SerialIoResult::Status::Ready, count};
    }
    SerialIoResult write(const uint8_t* data, size_t size) override {
        const size_t count = std::min(size, size_t{3});
        outgoing.insert(outgoing.end(), data, data + count);
        return {SerialIoResult::Status::WouldBlock, count};
    }
    const std::string& error() const override {
        return errorMessage;
    }

    bool opened = false;
    bool failRead = false;
    std::vector<uint8_t> incoming;
    std::vector<uint8_t> outgoing;
    std::string errorMessage = "simulated disconnect";
};

struct RobotLinkTest {
    static bool run() {
        using namespace std::chrono_literals;
        RobotLink link;
        RobotPoseTracker tracker;
        const auto now = RobotLink::Clock::time_point{10s};
        double replaySeconds = 0;
        link.setReplayCallback([&](double seconds) { replaySeconds = seconds; });
        link.processMessage(nlohmann::json::array({5, 7.5}), tracker, now);
        if (replaySeconds != 7.5) return false;
        link.processMessage(nlohmann::json::array({5, 0}), tracker, now);
        if (replaySeconds != 7.5) return false;
        const std::vector<uint8_t> expected{0x47, 0x56, 0x00, 0x06, 0x93, 0x00, 0x01,
                                            0xcd, 0x03, 0xe8, 0x8e, 0x07, 0x9e, 0xb1};
        if (!link.queue(nlohmann::json::array({0, 1, 1000})) || link.output != expected)
            return false;
        link.output.clear();
        const RobotPoseMeasurement measurement{
            now,
            {.pose = Pose3d(1_m, 2_m, 3_m, Rotation3d(0_rad, 0_rad, 0_rad)),
             .timestamp = 0_s,
             .usedTags = {},
             .averageTagDistance = 4_m},
            "camera",
            Pose3d(4_m, 5_m, 6_m, Rotation3d(0_rad, 0_rad, 0_rad))};
        if (RobotLink::visionMessage(measurement, 123) !=
            nlohmann::json::array({2, 123, 1.0, 2.0, 0.0, 4.0, 4.0, 5.0, 0.0}))
            return false;
        link.syncSequence = 1;
        link.syncSent = 9900000;
        if (!link.queue(nlohmann::json::array({1, 1, 9900000, 109920000, 109930000}))) return false;
        auto frame = std::move(link.output);
        link.output.clear();
        link.input.assign(frame.begin(), frame.begin() + 3);
        link.processInput(tracker, now);
        if (link.robotOffsetMicros) return false;
        link.input.insert(link.input.end(), frame.begin() + 3, frame.end());
        link.processInput(tracker, now);
        if (!link.robotOffsetMicros || *link.robotOffsetMicros != 99975000.0) return false;
        link.processMessage(nlohmann::json::array({4, 2}), tracker, now);
        link.processMessage(nlohmann::json::array({3, 109975000, 2.0, 3.0, 1.0, 1.0, 0.0, 0.5}),
                            tracker, now);
        if (link.externalMode != 2 || link.lastRobotPose != now) return false;
        link.processMessage(nlohmann::json::array({4, 0}), tracker, now);
        link.processMessage(nlohmann::json::array({3, 109975000, 2.0, 3.0, 1.0, 1.0, 0.0, 0.5}),
                            tracker, now);
        if (link.externalMode != 0 || link.lastRobotPose != RobotLink::Clock::time_point{})
            return false;
        frame.back() ^= 1;
        link.input = frame;
        link.robotOffsetMicros.reset();
        link.processInput(tracker, now);
        if (link.robotOffsetMicros) return false;

#ifdef _WIN32
        if (!validSerialPort("COM3") || !validSerialPort("com12") ||
            !validSerialPort("\\\\.\\COM42") || validSerialPort("COM0") ||
            validSerialPort("COM3:") || validSerialPort("/dev/ttyUSB0"))
            return false;
        link.port = "COM3";
#else
        if (!validSerialPort("/dev/ttyUSB0") || validSerialPort("COM3")) return false;
        link.port = "/dev/ttyUSB0";
#endif
        auto fake = std::make_unique<FakeSerialPort>();
        auto* transport = fake.get();
        link.serial = std::move(fake);
        for (int i = 0; i < 32; ++i)
            link.tick(tracker);
        if (transport->outgoing.size() < 8 || !link.output.empty()) return false;
        const auto request = nlohmann::json::from_msgpack(transport->outgoing.begin() + 4,
                                                          transport->outgoing.end() - 4);
        if (!request.is_array() || request.size() != 3 || request[0] != 0) return false;
        const int64_t robotNow = std::chrono::duration_cast<std::chrono::microseconds>(
                                     RobotLink::Clock::now().time_since_epoch())
                                     .count() +
                                 1000000;
        if (!link.queue(nlohmann::json::array({1, request[1], request[2], robotNow, robotNow})))
            return false;
        transport->incoming = std::move(link.output);
        link.output.clear();
        link.tick(tracker);
        if (!link.snapshot().at("connected").get<bool>()) return false;
        transport->failRead = true;
        link.tick(tracker);
        if (link.snapshot().at("connected").get<bool>() || transport->isOpen()) return false;
        transport->failRead = false;
        link.nextOpen = {};
        link.tick(tracker);
        return transport->isOpen() && !link.snapshot().at("connected").get<bool>();
    }
    static bool testRobotReadsGlobalSettings() {
        const auto path =
            std::filesystem::temp_directory_path() /
            ("goatvision-robot-global-" +
             std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())) /
            "global.json";
        auto settings = std::make_shared<GlobalSettings>(path);
        RobotLink link(settings);
        RobotPoseTracker tracker;
        auto fake = std::make_unique<FakeSerialPort>();
        auto* transport = fake.get();
        link.serial = std::move(fake);
#ifdef _WIN32
        const std::string port = "COM3";
#else
        const std::string port = "/dev/ttyUSB0";
#endif
        settings->setRobotSerialPort(port);
        link.tick(tracker);
        if (link.port != port || !transport->isOpen()) return false;
        settings->setRobotSerialPort("");
        link.tick(tracker);
        if (!link.port.empty() || transport->isOpen()) return false;
        settings->reset();
        std::filesystem::remove(path.parent_path());
        return true;
    }
};

// These test-only constructors supply calibration without opening a physical camera.
namespace Logger {
    std::shared_ptr<spdlog::logger> get(const std::string&) {
        return spdlog::default_logger();
    }
}  // namespace Logger

Camera::Camera(const CameraSettings& settings) : settings(settings), width(0), height(0) {}
CalibratedCamera::CalibratedCamera(Camera&& camera, Transform3d transform, Eigen::Matrix3d,
                                   std::array<double, 8>)
    : camera(std::move(camera)),
      robotToCamera(transform),
      cameraMatrix(cv::Mat::eye(3, 3, CV_64F)),
      distortionCoeffs(cv::Mat::zeros(1, 8, CV_64F)) {
    cameraMatrix.at<double>(0, 0) = 500;
    cameraMatrix.at<double>(1, 1) = 500;
    cameraMatrix.at<double>(0, 2) = 320;
    cameraMatrix.at<double>(1, 2) = 240;
    calibrated = true;
}
CalibratedCamera::~CalibratedCamera() = default;
int16_t CalibratedCamera::getWidth() const {
    return 640;
}
int16_t CalibratedCamera::getHeight() const {
    return 480;
}

void makeImageCorners(CameraDetectionObject& detection, const CalibratedCamera& camera,
                      const ApriltagFieldLayout& layout, uint8_t discriminator,
                      const Pose3d& robotPose, double pixelError = 0.5) {
    const auto corners = layout.getFieldTagCorners(detection.id, discriminator).value();
    const auto cameraPose = Pose3d(robotPose).wpilibPlus(camera.getRobotToCamera());
    const auto extrinsic = convertNWUToEDN(Transform3d(cameraPose, Pose3d()));
    const auto rotation = extrinsic.getRotation().toVector();
    const auto translation = extrinsic.getTranslation().getVector();
    std::vector<cv::Point3f> points(corners.begin(), corners.end());
    std::vector<cv::Point2f> image;
    cv::projectPoints(points, cv::Vec3d(rotation.x(), rotation.y(), rotation.z()),
                      cv::Vec3d(translation.x(), translation.y(), translation.z()),
                      camera.getCameraMatrix(), camera.getDistortionCoeffs(), image);
    for (size_t i = 0; i < 4; ++i)
        detection.corners[(i + 2) % 4] = {image[i].x + (i % 2 ? pixelError : -pixelError),
                                          image[i].y + (i < 2 ? pixelError : -pixelError)};
}

bool hasTags(const std::optional<EstimatedRobotPose>& pose,
             std::initializer_list<std::pair<uint8_t, uint8_t>> expected) {
    if (!pose || pose->usedTags.size() != expected.size()) return false;
    size_t i = 0;
    for (const auto& [id, discriminator] : expected) {
        const auto& tag = pose->usedTags[i++];
        if (tag.detection.id != id || tag.discriminator != discriminator) return false;
    }
    return true;
}

bool testKalmanFilter() {
    using namespace std::chrono_literals;
    const PoseKalmanFilter::TimePoint start{10s};
    PoseKalmanFilter filter;
    const PoseKalmanFilter::StandardDeviations noise{0.1, 0.1, 0.1, 0.1, 0.1, 0.1};
    const auto pose = [](double x, double yaw) {
        return Pose3d(meter_t(x), 0_m, 0_m, Rotation3d(0_rad, 0_rad, radian_t(yaw)));
    };
    if (!filter.update(start, pose(0.0, 3.13), noise) ||
        !filter.update(start + 100ms, pose(0.1, -3.13), noise))
        return false;
    const auto filtered = filter.poseAt(start + 100ms);
    if (!filtered || filtered->getX().value() <= 0.0 || filtered->getX().value() >= 0.1 ||
        std::abs(std::atan2(filtered->getRotation().getQuaternion().toRotationMatrix()(1, 0),
                            filtered->getRotation().getQuaternion().toRotationMatrix()(0, 0))) <
            3.0)
        return false;
    if (filter.update(start + 200ms, pose(20.0, 0.0), noise)) return false;
    if (!filter.update(start + 50ms, pose(0.05, 3.14), noise) ||
        filter.lastMeasurementTime() != start + 100ms)
        return false;
    const auto interpolated = filter.poseAt(start + 75ms);
    if (!interpolated || !std::isfinite(interpolated->getX().value()) ||
        std::abs(interpolated->getRotation().getQuaternion().toRotationMatrix()(0, 0) + 1.0) > 0.01)
        return false;
    if (std::abs(filter.poseAt(start + 100ms)->getX().value()) >= 0.2) return false;

    PoseKalmanFilter precise, uncertain;
    const PoseKalmanFilter::StandardDeviations largeNoise{0.5, 0.5, 0.5, 0.5, 0.5, 0.5};
    if (!precise.update(start, pose(0.0, 0.0), noise) ||
        !uncertain.update(start, pose(0.0, 0.0), noise) ||
        !precise.update(start + 100ms, pose(0.1, 0.0), noise) ||
        !uncertain.update(start + 100ms, pose(0.1, 0.0), largeNoise))
        return false;
    return precise.poseAt(start + 100ms)->getX().value() >
           uncertain.poseAt(start + 100ms)->getX().value();
}

bool testLowFrameRateStability() {
    using namespace std::chrono_literals;
    const PoseKalmanFilter::TimePoint start{15s};
    const PoseKalmanFilter::StandardDeviations noise{0.025, 0.025, 0.025, 0.05, 0.05, 0.05};
    for (int fps : {3, 5, 8}) {
        PoseKalmanFilter filter;
        const auto frameTime = std::chrono::microseconds(1'000'000 / fps);
        const int stop = fps * 2 + 4;
        for (int i = 0; i <= stop + 4; ++i) {
            const double actual = std::min(i - 3, stop - 3) * 0.7 / fps;
            const double measured = std::max(0.0, actual) + (i % 2 ? 0.015 : -0.015);
            const auto timestamp = start + i * frameTime;
            if (!filter.update(timestamp, Pose3d(meter_t(measured), 0_m, 0_m, Rotation3d()), noise))
                return false;
            const auto filtered = filter.poseAt(timestamp);
            if (!filtered || !std::isfinite(filtered->getX().value())) return false;
            if (i >= stop + 2 && std::abs(filtered->getX().value() - actual) > 0.06) {
                std::cerr << "Low FPS overshoot at " << fps << " FPS, frame " << i << ": "
                          << filtered->getX().value() - actual << '\n';
                return false;
            }
        }
    }
    return true;
}

bool testExternalPoseModes() {
    using namespace std::chrono_literals;
    using Mode = PoseKalmanFilter::ExternalMode;
    const PoseKalmanFilter::TimePoint start{100s};
    const PoseKalmanFilter::StandardDeviations noise{0.01, 0.01, 0.01, 0.01, 0.01, 0.01};
    const auto pose = [](double x) { return Pose3d(meter_t(x), 0_m, 0_m, Rotation3d()); };
    for (const Mode mode : {Mode::ExternalOnly, Mode::Filtered}) {
        PoseKalmanFilter filter;
        if (!filter.update(start, pose(0), noise) ||
            !filter.update(start + 100ms, pose(0.1), noise) ||
            !filter.update(start + 200ms, pose(0.2), noise) ||
            !filter.updateExternal(start + 50ms, Pose2d(5_m, 0_m, 0_rad), {1, 0, 0}, mode))
            return false;
        const auto rebased = filter.poseAt(start + 200ms);
        if (!rebased || rebased->getX().value() < 5.08 || rebased->getX().value() > 5.25)
            return false;
        if (!filter.hasVisionAt(start + 200ms)) return false;
    }
    PoseKalmanFilter filter;
    if (filter.updateExternal(start, Pose2d(0_m, 0_m, 0_rad), {0, 0, 0}, Mode::InternalOnly) ||
        !filter.updateExternal(start, Pose2d(0_m, 0_m, 90_deg), {0, 1, 1}, Mode::ExternalOnly))
        return false;
    const auto predicted = filter.poseAt(start + 100ms);
    return predicted && std::abs(predicted->getY().value() - 0.1) < 1e-6 &&
           std::abs(predicted->getRotation().z().value() - (std::numbers::pi / 2 + 0.1)) < 1e-6;
}

bool testSharedTracker(CalibratedCamera& camera) {
    using namespace std::chrono_literals;
    const Pose3d fieldA(1_m, 0_m, 0_m, Rotation3d());
    const Pose3d fieldB(1_m, 1_m, 0_m, Rotation3d(0_deg, 0_deg, 180_deg));
    const ApriltagFieldLayout layout({{2, 1, fieldA}, {2, 2, fieldB}}, 0.1_m);
    ApriltagPoseEstimator estimator(layout);
    RobotPoseTracker tracker;
    ApriltagDetectorSettings settings{};
    settings.alwaysUseSingleTagPoseEstimation = true;
    settings.singleTagPoseAlgorithm = SingleTagPoseAlgorithm::CLOSEST_TO_FLOOR;
    CameraDetectionUpdate update{};
    update.objects.resize(1);
    update.objects[0].id = 2;
    update.objects[0].type = CameraDetectionType::Apriltag;
    const auto start = PoseKalmanFilter::TimePoint{10s};
    const Transform3d original(Translation3d(1_m, 0_m, 0_m), Rotation3d());
    const Transform3d alternate(Translation3d(0.8_m, 0_m, 0_m), Rotation3d());
    makeImageCorners(update.objects[0], camera, layout, 1, Pose3d());
    update.captureTime = start;
    std::vector<ApriltagPoseEstimate> first{{2, original, 1.0, alternate, 1.01, 0}};
    const auto initial = tracker.update("first", camera, update, first, settings, estimator);
    if (!initial.raw || !initial.filtered || first[0].discriminator != 1) return false;
    const auto firstMeasurement = tracker.takeMeasurement(start + 10ms);
    if (!firstMeasurement || firstMeasurement->captureTime != start ||
        firstMeasurement->cameraId != "first" || tracker.takeMeasurement(start + 10ms))
        return false;

    update.captureTime = start + 100ms;
    std::vector<ApriltagPoseEstimate> reversed{{2, alternate, 0.99, original, 1.0, 0}};
    const auto stable = tracker.update("first", camera, update, reversed, settings, estimator);
    if (!stable.raw || !stable.filtered || reversed[0].discriminator != 1 ||
        std::abs(reversed[0].poseBest.getX().value() - 1.0) > 1e-6)
        return false;
    update.captureTime = start + 110ms;
    std::vector<ApriltagPoseEstimate> emptyFrame;
    tracker.update("first", camera, update, emptyFrame, settings, estimator);
    if (tracker.takeMeasurement(start + 120ms)) return false;

    update.captureTime = start + 50ms;
    const Transform3d secondCameraTag(Pose3d(0.1_m, 0_m, 0_m, Rotation3d()), fieldB);
    makeImageCorners(update.objects[0], camera, layout, 2, Pose3d(0.1_m, 0_m, 0_m, Rotation3d()));
    std::vector<ApriltagPoseEstimate> second{{2, secondCameraTag, 0.5, Transform3d(), -1.0, 0}};
    const auto shared = tracker.update("second", camera, update, second, settings, estimator);
    if (!shared.raw || !shared.filtered || second[0].discriminator != 2 ||
        shared.sourceCameraId != "first" || shared.filtered->pose.getX().value() <= 0.005 ||
        shared.filtered->pose.getX().value() >= 0.2)
        return false;

    update.captureTime = start + 200ms;
    makeImageCorners(update.objects[0], camera, layout, 1, Pose3d());
    update.objects.push_back(CameraDetectionObject{});
    update.objects[1].id = 9;
    settings.singleTagPoseAlgorithm = SingleTagPoseAlgorithm::LOWEST_AMBIGUITY;
    std::vector<ApriltagPoseEstimate> withUnknown{
        {9, original, 0.1, Transform3d(), -1.0, 1},
        {2, original, 1.0, Transform3d(), -1.0, 0},
    };
    const auto known = tracker.update("first", camera, update, withUnknown, settings, estimator);
    if (!known.raw || known.raw->usedTags.size() != 1 || known.raw->usedTags[0].detection.id != 2 ||
        std::abs(withUnknown[1].poseBest.getX().value() - 1.0) >= 1e-6)
        return false;
    update.captureTime = start + 300ms;
    std::vector<ApriltagPoseEstimate> clearAlternative{{2, alternate, 0.01, original, 1e6, 0}};
    makeImageCorners(update.objects[0], camera, layout, 1, Pose3d(0.2_m, 0_m, 0_m, Rotation3d()));
    tracker.update("first", camera, update, clearAlternative, settings, estimator);
    if (std::abs(clearAlternative[0].poseBest.getX().value() - 0.8) >= 1e-6) return false;

    update.captureTime = start + 400ms;
    update.objects[1].id = 2;
    const Transform3d fieldBFromOrigin(Pose3d(), fieldB);
    makeImageCorners(update.objects[0], camera, layout, 1, Pose3d());
    makeImageCorners(update.objects[1], camera, layout, 2, Pose3d());
    std::vector<ApriltagPoseEstimate> simultaneous{
        {2, original, 0.2, Transform3d(), -1.0, 0},
        {2, fieldBFromOrigin, 0.2, Transform3d(), -1.0, 1},
    };
    const auto both = tracker.update("first", camera, update, simultaneous, settings, estimator);
    if (!both.raw || simultaneous[0].discriminator != 1 || simultaneous[1].discriminator != 2)
        return false;
    update.captureTime = start + 500ms;
    std::vector<ApriltagPoseEstimate> competing{
        {2, original, 0.2, Transform3d(), -1.0, 0},
        {2, original, 0.2, Transform3d(), -1.0, 1},
    };
    tracker.update("first", camera, update, competing, settings, estimator);
    if (competing[0].discriminator == 0 || competing[1].discriminator == 0 ||
        competing[0].discriminator == competing[1].discriminator)
        return false;
    update.captureTime = start + 2s;
    std::vector<ApriltagPoseEstimate> none;
    const auto lost = tracker.update("first", camera, update, none, settings, estimator);
    if (lost.raw || lost.filtered) return false;
    update.captureTime = start + 2100ms;
    std::vector<ApriltagPoseEstimate> reacquired{{2, original, 0.2, Transform3d(), -1.0, 0}};
    const auto recovered = tracker.update("first", camera, update, reacquired, settings, estimator);
    if (!recovered.raw || !recovered.filtered) return false;
    update.captureTime = start + 2200ms;
    settings.singleTagPoseAlgorithm = SingleTagPoseAlgorithm::DISTANCE_TRIG_SOLVE;
    estimator.updateRobotOrientation(update.timestamp, Rotation2d(90_deg));
    std::vector<ApriltagPoseEstimate> fallback{{2, original, 0.2, Transform3d(), -1.0, 0}};
    const auto withoutRobot =
        tracker.update("first", camera, update, fallback, settings, estimator);
    if (!withoutRobot.raw || std::abs(withoutRobot.raw->pose.getX().value()) >= 1e-6 ||
        std::abs(withoutRobot.raw->pose.getRotation().z().value()) >= 1e-6)
        return false;
    update.captureTime = start + 2300ms;
    tracker.setRobotMode(RobotPoseTracker::ExternalMode::ExternalOnly);
    tracker.setRobotPose(update.captureTime, Pose2d(0_m, 0_m, 90_deg), 0.0, 0.0, 0.0);
    update.objects[0].centerYawPitch = Rotation3d(0_rad, 0_rad, 90_deg);
    std::vector<ApriltagPoseEstimate> withRobot{{2, original, 0.2, Transform3d(), -1.0, 0}};
    const auto heading = tracker.update("first", camera, update, withRobot, settings, estimator);
    if (!heading.raw ||
        std::abs(heading.raw->pose.getRotation().z().value() - std::numbers::pi / 2) > 1e-6)
        return false;
    tracker.clearRobotPose();
    update.captureTime = start + 2400ms;
    std::vector<ApriltagPoseEstimate> disconnected{{2, original, 0.2, Transform3d(), -1.0, 0}};
    const auto afterDisconnect =
        tracker.update("first", camera, update, disconnected, settings, estimator);
    return afterDisconnect.raw &&
           std::abs(afterDisconnect.raw->pose.getRotation().z().value()) < 1e-6;
}

bool testRejectedTrackerFrame(CalibratedCamera& camera) {
    using namespace std::chrono_literals;
    const ApriltagFieldLayout layout({{2, 1, Pose3d(1_m, 0_m, 0_m, Rotation3d())}}, 0.1_m);
    ApriltagPoseEstimator estimator(layout);
    RobotPoseTracker tracker;
    ApriltagDetectorSettings settings{};
    settings.singleTagPoseAlgorithm = SingleTagPoseAlgorithm::LOWEST_AMBIGUITY;
    CameraDetectionUpdate update{};
    update.objects.resize(1);
    update.objects[0].id = 2;
    update.objects[0].type = CameraDetectionType::Apriltag;
    makeImageCorners(update.objects[0], camera, layout, 1, Pose3d(), 0.0);
    const auto start = PoseKalmanFilter::TimePoint{80s};
    update.captureTime = start;
    std::vector<ApriltagPoseEstimate> first{
        {2, Transform3d(Translation3d(1_m, 0_m, 0_m), Rotation3d()), 0.1, Transform3d(), -1.0, 0}};
    const auto initial = tracker.update("camera", camera, update, first, settings, estimator);
    if (!initial.raw || !initial.filtered) return false;
    update.captureTime = start + 100ms;
    std::vector<ApriltagPoseEstimate> outlier{
        {2, Transform3d(Translation3d(-3_m, 0_m, 0_m), Rotation3d()), 0.1, Transform3d(), -1.0, 0}};
    const auto rejected = tracker.update("camera", camera, update, outlier, settings, estimator);
    if (rejected.raw || rejected.filtered || !rejected.sourceCameraId.empty() ||
        tracker.takeMeasurement(start + 110ms))
        return false;
    update.captureTime = start + 200ms;
    std::vector<ApriltagPoseEstimate> empty;
    const auto missing = tracker.update("camera", camera, update, empty, settings, estimator);
    if (missing.raw || missing.filtered || !missing.sourceCameraId.empty()) return false;
    update.captureTime = start + 300ms;
    std::vector<ApriltagPoseEstimate> recovered{
        {2, Transform3d(Translation3d(1_m, 0_m, 0_m), Rotation3d()), 0.1, Transform3d(), -1.0, 0}};
    const auto valid = tracker.update("camera", camera, update, recovered, settings, estimator);
    return valid.raw && valid.filtered && tracker.takeMeasurement(start + 310ms).has_value();
}

bool testMeasurementNoise(const CalibratedCamera& camera) {
    const ApriltagFieldLayout layout(
        {
            {2, 1, Pose3d(2_m, 0_m, 0_m, Rotation3d())},
            {3, 1, Pose3d(2_m, 0.4_m, 0_m, Rotation3d())},
        },
        0.1_m);
    CameraDetectionObject detection{};
    detection.id = 2;
    makeImageCorners(detection, camera, layout, 1, Pose3d(), 0.05);
    EstimatedRobotPose estimate{
        .pose = Pose3d(),
        .timestamp = 0_s,
        .usedTags = {{detection, 1}},
        .averageTagDistance = 2_m,
    };
    const auto close = estimatePoseMeasurementNoise(estimate, camera, layout);
    makeImageCorners(estimate.usedTags[0].detection, camera, layout, 1, Pose3d(), 0.1);
    const auto noisy = estimatePoseMeasurementNoise(estimate, camera, layout);
    estimate.pose = Pose3d(-2_m, 0_m, 0_m, Rotation3d());
    makeImageCorners(estimate.usedTags[0].detection, camera, layout, 1, estimate.pose, 0.05);
    const auto distant = estimatePoseMeasurementNoise(estimate, camera, layout);
    estimate.pose = Pose3d();
    estimate.usedTags[0].detection = detection;
    CameraDetectionObject other{};
    other.id = 3;
    makeImageCorners(other, camera, layout, 1, estimate.pose, 0.05);
    estimate.usedTags.push_back({other, 1});
    const auto multiple = estimatePoseMeasurementNoise(estimate, camera, layout);
    estimate.usedTags[0].detection.corners[0].first = std::numeric_limits<double>::quiet_NaN();
    const auto invalid = estimatePoseMeasurementNoise(estimate, camera, layout);
    return close && noisy && distant && multiple && !invalid && (*noisy)[0] > (*close)[0] * 1.9 &&
           (*distant)[0] > (*close)[0] && (*multiple)[0] < (*close)[0];
}

bool testMeasurementNoiseFallback(const CalibratedCamera& camera) {
    const ApriltagFieldLayout layout({{2, 1, Pose3d(2_m, 0_m, 0_m, Rotation3d())}}, 0.1_m);
    EstimatedRobotPose estimate{
        .pose = Pose3d(),
        .timestamp = 0_s,
        .usedTags = {{CameraDetectionObject{}, 1}},
        .averageTagDistance = 2_m,
    };
    auto& detection = estimate.usedTags[0].detection;
    detection.id = 2;
    makeImageCorners(detection, camera, layout, 1, estimate.pose, 0.05);
    estimate.pose = Pose3d(10_m, 0_m, 0_m, Rotation3d());
    const auto fallback = estimatePoseMeasurementNoise(estimate, camera, layout);
    if (!fallback) return false;
    for (size_t i = 0; i < fallback->size(); ++i)
        if (!std::isfinite((*fallback)[i]) || (*fallback)[i] <= 0.0) return false;
    detection.corners[0].first = std::numeric_limits<double>::quiet_NaN();
    return !estimatePoseMeasurementNoise(estimate, camera, layout);
}

bool testNoiseBounds(const CalibratedCamera& camera) {
    const ApriltagFieldLayout layout({{2, 1, Pose3d(2_m, 0_m, 0_m, Rotation3d())}}, 0.1_m);
    EstimatedRobotPose estimate{
        .pose = Pose3d(),
        .timestamp = 0_s,
        .usedTags = {{CameraDetectionObject{}, 1}},
        .averageTagDistance = 2_m,
    };
    auto& detection = estimate.usedTags[0].detection;
    detection.id = 2;
    makeImageCorners(detection, camera, layout, 1, estimate.pose, 0.0);
    const auto minimum = estimatePoseMeasurementNoise(estimate, camera, layout);
    makeImageCorners(detection, camera, layout, 1, estimate.pose, 100.0);
    const auto maximum = estimatePoseMeasurementNoise(estimate, camera, layout);
    if (!minimum || !maximum) return false;
    for (size_t i = 0; i < 6; ++i) {
        const double lower = i < 3 ? 0.0005 : 0.05 * std::numbers::pi / 180.0;
        const double upper = i < 3 ? 0.02 : 3.0 * std::numbers::pi / 180.0;
        if (std::abs((*minimum)[i] - lower) > 1e-10 || std::abs((*maximum)[i] - upper) > 1e-10)
            return false;
    }
    return true;
}

bool testAmbiguityNoise(const CalibratedCamera& camera) {
    const ApriltagFieldLayout layout({{2, 1, Pose3d(2_m, 0_m, 0_m, Rotation3d())}}, 0.1_m);
    EstimatedRobotPose estimate{
        .pose = Pose3d(),
        .timestamp = 0_s,
        .usedTags = {{CameraDetectionObject{}, 1}},
        .averageTagDistance = 2_m,
    };
    auto& detection = estimate.usedTags[0].detection;
    detection.id = 2;
    makeImageCorners(detection, camera, layout, 1, estimate.pose, 0.05);
    const Transform3d best(Translation3d(2_m, 0_m, 0_m), Rotation3d());
    const Transform3d alternate(Translation3d(2.1_m, 0_m, 0_m), Rotation3d());
    std::vector<ApriltagPoseEstimate> tags{{2, best, 0.8, alternate, 1.0, 0}};
    tags[0].discriminator = 1;
    const auto ambiguous = estimatePoseMeasurementNoise(estimate, camera, layout, tags);
    tags[0].errorBest = 0.1;
    const auto clear = estimatePoseMeasurementNoise(estimate, camera, layout, tags);
    const auto baseline = estimatePoseMeasurementNoise(estimate, camera, layout);
    return ambiguous && clear && baseline && (*ambiguous)[0] > (*baseline)[0] &&
           std::abs((*clear)[0] - (*baseline)[0]) < 1e-12;
}

bool testAmbiguitySelection(const CalibratedCamera& camera) {
    const ApriltagFieldLayout layout({{2, 1, Pose3d(1_m, 0_m, 0_m, Rotation3d())}}, 0.1_m);
    CameraDetectionUpdate update{};
    update.objects.resize(1);
    const Transform3d best(Translation3d(0.8_m, 0_m, 0_m), Rotation3d());
    const Transform3d alternate(Translation3d(1_m, 0_m, 0_m), Rotation3d());
    PoseObservationMatcher matcher;
    std::vector<ApriltagPoseEstimate> clear{{2, best, 0.69, alternate, 1.0, 0}};
    const auto selected = matcher.match("camera", camera, update, clear, layout, Pose3d());
    if (selected.tags.empty() || std::abs(clear[0].poseBest.getX().value() - 0.8) > 1e-6)
        return false;
    std::vector<ApriltagPoseEstimate> ambiguous{{2, best, 0.8, alternate, 1.0, 0}};
    const auto temporal = matcher.match("other", camera, update, ambiguous, layout, Pose3d());
    if (temporal.tags.empty() || std::abs(ambiguous[0].poseBest.getX().value() - 1.0) > 1e-6 ||
        std::abs(ambiguous[0].getAmbiguity() - 0.8) > 1e-6)
        return false;
    std::vector<ApriltagPoseEstimate> startup{{2, best, 0.9, alternate, 1.0, 0}};
    const auto initial = matcher.match("startup", camera, update, startup, layout, std::nullopt);
    return !initial.tags.empty() && std::abs(startup[0].poseBest.getX().value() - 0.8) < 1e-6;
}

bool testRecentTagFlip(const CalibratedCamera& camera) {
    using namespace std::chrono_literals;
    const ApriltagFieldLayout layout({{2, 1, Pose3d()}}, 0.018_m);
    CameraDetectionUpdate update{};
    update.objects.resize(1);
    update.objects[0].id = 2;
    const auto pose = [](double x, double y, double degrees) {
        return Pose3d(meter_t(x), meter_t(y), 0_m,
                      Rotation3d(0_rad, 0_rad, radian_t(degrees * std::numbers::pi / 180.0)));
    };
    const auto field = *layout.getTagPose(2, 1);
    const auto observe = [&](PoseObservationMatcher& matcher, const Pose3d& best,
                             const Pose3d& alternate, double bestError, double altError,
                             const std::optional<Pose3d>& seed, int frame) {
        update.captureTime = PoseKalmanFilter::TimePoint{95s} + frame * 100ms;
        std::vector<ApriltagPoseEstimate> tags{
            {2, Transform3d(best, field), bestError, Transform3d(alternate, field), altError, 0}};
        auto match = matcher.match("camera", camera, update, tags, layout, seed);
        const auto chosen = tags.front().poseBest;
        matcher.commit(std::move(match));
        return chosen.getTranslation().getVector();
    };
    const auto left = pose(3, 0.6, 170), right = pose(3, -0.6, 190);
    const auto seed = pose(3, -0.55, 190);
    PoseObservationMatcher recent;
    const auto initial = observe(recent, right, left, 0.9, 1.0, seed, 0);
    const auto flipped = observe(recent, left, right, 0.9, 1.0, seed, 1);
    if (initial.isApprox(Transform3d(right, field).getTranslation().getVector(), 1e-6) == false ||
        flipped.isApprox(initial, 1e-6) == false)
        return false;

    PoseObservationMatcher wrongPerspective;
    const auto wrong = pose(3, -0.6, 280);
    const auto unsafeSeed = pose(3, -0.55, 180);
    const auto safe = observe(wrongPerspective, left, wrong, 0.9, 1.0, unsafeSeed, 0);
    if (!safe.isApprox(Transform3d(left, field).getTranslation().getVector(), 1e-6)) return false;

    PoseObservationMatcher stale;
    const auto staleBest = observe(stale, left, right, 0.9, 1.0, std::nullopt, 0);
    if (!staleBest.isApprox(Transform3d(left, field).getTranslation().getVector(), 1e-6))
        return false;

    PoseObservationMatcher distant;
    const auto farLeft = pose(1.3, 0.4, 170), farRight = pose(1.3, -0.4, 190);
    const auto farSeed = pose(1.3, -0.35, 190);
    const auto distantChoice = observe(distant, farLeft, farRight, 0.7, 1.0, farSeed, 0);
    if (!distantChoice.isApprox(Transform3d(farRight, field).getTranslation().getVector(), 1e-6))
        return false;
    const auto stillRight = observe(distant, farRight, farLeft, 0.7, 1.0, farSeed, 1);
    const auto leftSeed = pose(1.3, 0.35, 170);
    const auto flippedLeft = observe(distant, farRight, farLeft, 0.7, 1.0, leftSeed, 2);
    if (!stillRight.isApprox(distantChoice, 1e-6) ||
        !flippedLeft.isApprox(Transform3d(farLeft, field).getTranslation().getVector(), 1e-6))
        return false;
    PoseObservationMatcher boundary;
    const auto boundaryLeft = pose(0.5, 0.15, 170), boundaryRight = pose(0.5, -0.15, 190);
    const auto boundarySeed = pose(0.5, -0.12, 190);
    const auto boundaryChoice =
        observe(boundary, boundaryLeft, boundaryRight, 0.7, 1.0, boundarySeed, 0);
    if (!boundaryChoice.isApprox(Transform3d(boundaryRight, field).getTranslation().getVector(),
                                 1e-6))
        return false;
    PoseObservationMatcher close;
    const auto closeLeft = pose(0.4, 0.1, 170), closeRight = pose(0.4, -0.1, 190);
    const auto closeSeed = pose(0.4, -0.08, 190);
    const auto nearbyChoice = observe(close, closeLeft, closeRight, 0.7, 1.0, closeSeed, 0);
    return nearbyChoice.isApprox(Transform3d(closeLeft, field).getTranslation().getVector(), 1e-6);
}

bool testTrackerFlipSeedFreshness(const CalibratedCamera& camera) {
    using namespace std::chrono_literals;
    const ApriltagFieldLayout layout({{2, 1, Pose3d(1_m, 0_m, 0_m, Rotation3d())}}, 0.1_m);
    ApriltagPoseEstimator estimator(layout);
    ApriltagDetectorSettings settings{};
    settings.singleTagPoseAlgorithm = SingleTagPoseAlgorithm::LOWEST_AMBIGUITY;
    CameraDetectionUpdate update{};
    update.objects.resize(1);
    update.objects[0].id = 2;
    update.objects[0].type = CameraDetectionType::Apriltag;
    makeImageCorners(update.objects[0], camera, layout, 1, Pose3d(), 0.0);
    const Transform3d correct(Translation3d(1_m, 0_m, 0_m), Rotation3d());
    const Transform3d wrong(Translation3d(0.8_m, 0_m, 0_m), Rotation3d());
    const auto start = PoseKalmanFilter::TimePoint{100s};
    const auto run = [&](RobotPoseTracker& tracker, int milliseconds, const Transform3d& best,
                         const Transform3d& alternate) {
        update.captureTime = start + std::chrono::milliseconds(milliseconds);
        std::vector<ApriltagPoseEstimate> tags{{2, best, 0.9, alternate, 1.0, 0}};
        tracker.update("camera", camera, update, tags, settings, estimator);
        return tags.front().poseBest.getX().value();
    };
    RobotPoseTracker stale;
    run(stale, 0, correct, wrong);
    if (std::abs(run(stale, 1000, wrong, correct) - 0.8) > 1e-6) return false;
    RobotPoseTracker recent;
    run(recent, 0, correct, wrong);
    if (std::abs(run(recent, 100, wrong, correct) - 1.0) > 1e-6) return false;
    RobotPoseTracker external;
    external.setRobotMode(RobotPoseTracker::ExternalMode::Filtered);
    external.setRobotPose(start, Pose2d(0_m, 0_m, 0_rad), 0.0, 0.0, 0.0);
    return std::abs(run(external, 100, wrong, correct) - 1.0) < 1e-6;
}

bool testKnownFaceFlipDoesNotUseFieldFacing(const CalibratedCamera& camera) {
    const ApriltagFieldLayout layout({{2, 1, Pose3d(1.5_m, 0_m, 0_m, Rotation3d())}}, 0.018_m);
    CameraDetectionUpdate update{};
    update.objects.resize(1);
    update.objects[0].id = 2;
    const Transform3d correct(Translation3d(1.5_m, 0_m, 0_m), Rotation3d());
    const Transform3d wrong(Translation3d(1.3_m, 0_m, 0_m), Rotation3d());
    std::vector<ApriltagPoseEstimate> tags{{2, wrong, 0.9, correct, 1.0, 0}};
    PoseObservationMatcher matcher;
    const auto match = matcher.match("camera", camera, update, tags, layout, Pose3d());
    return !match.tags.empty() && tags.front().discriminator == 1 &&
           std::abs(tags.front().poseBest.getX().value() - 1.5) < 1e-6;
}

bool testStationaryCameraKeepsTagBranch(const CalibratedCamera& camera) {
    using namespace std::chrono_literals;
    const ApriltagFieldLayout layout({{0, 1, Pose3d()}}, 0.018_m);
    CameraDetectionUpdate update{};
    update.objects.resize(1);
    update.objects[0].id = 0;
    const auto start = PoseKalmanFilter::TimePoint{115s};
    const Transform3d first(Translation3d(0.34_m, 0.02_m, 0.06_m),
                            Rotation3d(-178_deg, 7_deg, -158_deg));
    const Transform3d flipped(Translation3d(0.34_m, 0.02_m, 0.06_m),
                              Rotation3d(178_deg, 8_deg, 165_deg));
    auto tagToRobot = -first - camera.getRobotToCamera();
    const auto seed = Pose3d() + tagToRobot;
    const auto observe = [&](PoseObservationMatcher& matcher, const Transform3d& best,
                             const Transform3d& alternate, double bestError, double altError,
                             int frame) {
        update.captureTime = start + frame * 100ms;
        std::vector<ApriltagPoseEstimate> tags{{0, best, bestError, alternate, altError, 0}};
        auto match = matcher.match("camera", camera, update, tags, layout, seed);
        const auto chosen = tags.front().poseBest;
        matcher.commit(std::move(match));
        return chosen;
    };
    PoseObservationMatcher stationary;
    if (observe(stationary, first, flipped, 0.02, 0.1, 0)
            .getRotation()
            .getQuaternion()
            .angularDistance(first.getRotation().getQuaternion()) > 1e-6)
        return false;
    for (int frame = 1; frame <= 6; ++frame) {
        const auto chosen = frame % 2 ? observe(stationary, flipped, first, 0.02, 0.1, frame)
                                      : observe(stationary, first, flipped, 0.02, 0.1, frame);
        if (chosen.getRotation().getQuaternion().angularDistance(
                first.getRotation().getQuaternion()) > 1e-6)
            return false;
    }
    PoseObservationMatcher clearlyWrong;
    observe(clearlyWrong, first, flipped, 0.02, 0.1, 0);
    const auto rejected = observe(clearlyWrong, flipped, first, 0.02, 10.0, 1);
    if (rejected.getRotation().getQuaternion().angularDistance(
            flipped.getRotation().getQuaternion()) > 1e-6)
        return false;

    RobotPoseTracker tracker;
    ApriltagPoseEstimator estimator(layout);
    ApriltagDetectorSettings settings{};
    settings.singleTagPoseAlgorithm = SingleTagPoseAlgorithm::LOWEST_AMBIGUITY;
    makeImageCorners(update.objects[0], camera, layout, 1, seed, 0.0);
    for (int frame = 0; frame < 6; ++frame) {
        update.captureTime = start + frame * 100ms;
        std::vector<ApriltagPoseEstimate> tags{
            {0, frame % 2 ? flipped : first, 0.02, frame % 2 ? first : flipped, 0.1, 0}};
        const auto tracked = tracker.update("camera", camera, update, tags, settings, estimator);
        if (!tracked.raw || !tracked.filtered ||
            tags.front().poseBest.getRotation().getQuaternion().angularDistance(
                first.getRotation().getQuaternion()) > 1e-6)
            return false;
    }
    return true;
}

bool testRealTagFlipAtHalfMeter(const CalibratedCamera& camera) {
    using namespace std::chrono_literals;
    const ApriltagFieldLayout layout({{2, 1, Pose3d()}}, 0.018_m);
    ApriltagPoseEstimator estimator(layout);
    CameraDetectionUpdate update{};
    update.objects.resize(1);
    update.objects[0].id = 2;
    update.objects[0].type = CameraDetectionType::Apriltag;
    int checked = 0;
    bool checkedHalfMeter = false;
    for (double distance : {0.6, 1.2, 2.0}) {
        const Pose3d robot(meter_t(distance), 0.12_m, 0_m, Rotation3d(0_rad, 0_rad, 180_deg));
        update.captureTime = PoseKalmanFilter::TimePoint{120s} +
                             std::chrono::milliseconds(static_cast<int>(distance * 1000));
        makeImageCorners(update.objects[0], camera, layout, 1, robot, 0.0);
        for (size_t corner = 0; corner < 4; ++corner) {
            update.objects[0].corners[corner].first += 0.1 * std::sin(corner * 1.7);
            update.objects[0].corners[corner].second += 0.1 * std::cos(corner * 2.1);
        }
        auto tags = estimator.estimateTagPoses(camera, update);
        if (tags.empty() || tags.front().errorAlt < 0.0) continue;
        auto& tag = tags.front();
        const auto robotFor = [&](const Transform3d& transform) {
            auto tagToRobot = -transform - camera.getRobotToCamera();
            return Pose3d() + tagToRobot;
        };
        const auto distanceTo = [&](const Pose3d& candidate) {
            return std::hypot(candidate.getX().value() - robot.getX().value(),
                              candidate.getY().value() - robot.getY().value());
        };
        const auto best = robotFor(tag.poseBest);
        const auto alternate = robotFor(tag.poseAlt);
        if (std::abs(distanceTo(best) - distanceTo(alternate)) < 0.15) continue;
        if (distanceTo(best) < distanceTo(alternate)) {
            std::swap(tag.poseBest, tag.poseAlt);
            std::swap(tag.errorBest, tag.errorAlt);
        }
        const auto wrongDistance = distanceTo(robotFor(tag.poseBest));
        const auto correctDistance = distanceTo(robotFor(tag.poseAlt));
        tag.errorBest = 0.9;
        tag.errorAlt = 1.0;
        PoseObservationMatcher matcher;
        const auto match = matcher.match("camera", camera, update, tags, layout, robot);
        if (match.tags.empty() || distanceTo(robotFor(tag.poseBest)) > correctDistance + 0.01 ||
            distanceTo(robotFor(tag.poseBest)) >= wrongDistance - 0.01)
            return false;
        ++checked;
        if (distance == 0.6) checkedHalfMeter = true;
    }
    return checked > 0 && checkedHalfMeter;
}

bool testCentralGoalFaceMatching(const CalibratedCamera& camera) {
    using namespace std::chrono_literals;
    const ApriltagFieldLayout layout(
        {
            {2, 1,
             Pose3d(0_m, -0.05_m, 0_m, Rotation3d(0_rad, 0_rad, radian_t(-std::numbers::pi / 2)))},
            {2, 2, Pose3d(0.05_m, 0_m, 0_m, Rotation3d())},
            {2, 3,
             Pose3d(0_m, 0.05_m, 0_m, Rotation3d(0_rad, 0_rad, radian_t(std::numbers::pi / 2)))},
            {2, 4, Pose3d(-0.05_m, 0_m, 0_m, Rotation3d(0_rad, 0_rad, radian_t(std::numbers::pi)))},
        },
        0.1_m);
    CameraDetectionUpdate update{};
    update.objects.resize(1);
    update.objects[0].id = 2;
    const auto start = PoseKalmanFilter::TimePoint{90s};
    const auto pose = [](double x, double y, double degrees) {
        return Pose3d(meter_t(x), meter_t(y), 0_m,
                      Rotation3d(0_rad, 0_rad, radian_t(degrees * std::numbers::pi / 180.0)));
    };
    const auto observe = [&](PoseObservationMatcher& matcher, const Pose3d& seed, uint8_t face,
                             double yawNoise, int frame) {
        update.captureTime = start + frame * 100ms;
        const auto field = *layout.getTagPose(2, face);
        auto transform = Transform3d(seed, field);
        if (yawNoise != 0.0)
            transform = Transform3d(
                transform.getTranslation(),
                transform.getRotation() +
                    Rotation3d(0_rad, 0_rad, radian_t(yawNoise * std::numbers::pi / 180.0)));
        std::vector<ApriltagPoseEstimate> tags{{2, transform, 0.1, Transform3d(), -1.0, 0}};
        auto match = matcher.match("camera", camera, update, tags, layout, seed);
        const auto discriminator = tags.front().discriminator;
        matcher.commit(std::move(match));
        return discriminator;
    };

    PoseObservationMatcher corner;
    const auto cornerInitial = observe(corner, pose(3, 3, 225), 2, 0, 0);
    const auto cornerNoisy = observe(corner, pose(3, 3, 225), 2, 65, 1);
    const auto cornerRepeated = observe(corner, pose(3, 3, 225), 2, 65, 2);
    if (cornerInitial != 2 || cornerNoisy != 2 || cornerRepeated != 2) {
        std::cerr << "Corner faces " << int(cornerInitial) << ' ' << int(cornerNoisy) << ' '
                  << int(cornerRepeated) << '\n';
        return false;
    }

    PoseObservationMatcher distant;
    const auto distantInitial = observe(distant, pose(3, 0, 180), 2, 0, 0);
    const auto distantNoisy = observe(distant, pose(3, 0, 180), 2, 60, 1);
    const auto distantRepeated = observe(distant, pose(3, 0, 180), 2, 60, 2);
    const auto switched = observe(distant, pose(0, 3, 270), 3, 0, 3);
    const auto opposite = observe(distant, pose(-3, 0, 0), 4, 0, 4);
    if (distantInitial != 2 || distantNoisy != 2 || distantRepeated != 2 || switched != 3 ||
        opposite != 4) {
        std::cerr << "Distant faces " << int(distantInitial) << ' ' << int(distantNoisy) << ' '
                  << int(distantRepeated) << ' ' << int(switched) << ' ' << int(opposite) << '\n';
        return false;
    }
    PoseObservationMatcher flip;
    const auto seed = pose(1.3, 0, 180);
    if (observe(flip, seed, 2, 0, 0) != 2) return false;
    update.captureTime = start + 100ms;
    const auto field = *layout.getTagPose(2, 2);
    const auto correct = Transform3d(seed, field);
    const auto wrong = Transform3d(pose(1.3, 0.4, 170), field);
    std::vector<ApriltagPoseEstimate> tags{{2, wrong, 0.9, correct, 1.0, 0}};
    auto match = flip.match("camera", camera, update, tags, layout, seed);
    if (tags.front().discriminator != 2 ||
        !tags.front().poseBest.getTranslation().getVector().isApprox(
            correct.getTranslation().getVector(), 1e-6))
        return false;
    return true;
}

bool testMeasuredNoiseResponse(const CalibratedCamera& camera, double pixelError) {
    using namespace std::chrono_literals;
    const ApriltagFieldLayout layout({{2, 1, Pose3d(2_m, 0_m, 0_m, Rotation3d())}}, 0.1_m);
    PoseKalmanFilter filter;
    const PoseKalmanFilter::TimePoint start{20s};
    EstimatedRobotPose estimate{
        .pose = Pose3d(),
        .timestamp = 0_s,
        .usedTags = {{CameraDetectionObject{}, 1}},
        .averageTagDistance = 2_m,
    };
    estimate.usedTags[0].detection.id = 2;
    for (int i = 0; i < 30; ++i) {
        const double measuredX = 0.01 * i + (i % 2 ? 0.004 : -0.004);
        estimate.pose = Pose3d(meter_t(measuredX), 0_m, 0_m, Rotation3d());
        makeImageCorners(estimate.usedTags[0].detection, camera, layout, 1, estimate.pose,
                         pixelError);
        const auto noise = estimatePoseMeasurementNoise(estimate, camera, layout);
        if (!noise || !filter.update(start + i * 33ms, estimate.pose, *noise)) {
            std::cerr << "Motion measurement rejected at frame " << i << '\n';
            return false;
        }
    }
    const auto filtered = filter.poseAt(start + 29 * 33ms);
    if (!filtered || std::abs(filtered->getX().value() - 0.29) >= 0.02) return false;

    PoseKalmanFilter stationary;
    double filteredError = 0.0, rawError = 0.0;
    for (int i = 0; i < 30; ++i) {
        const double measuredX = i % 2 ? 0.004 : -0.004;
        estimate.pose = Pose3d(meter_t(measuredX), 0_m, 0_m, Rotation3d());
        makeImageCorners(estimate.usedTags[0].detection, camera, layout, 1, estimate.pose,
                         pixelError);
        const auto noise = estimatePoseMeasurementNoise(estimate, camera, layout);
        if (!noise || !stationary.update(start + i * 33ms, estimate.pose, *noise)) return false;
        if (i >= 5) {
            const double value = stationary.poseAt(start + i * 33ms)->getX().value();
            filteredError += value * value;
            rawError += measuredX * measuredX;
        }
    }
    return filteredError < rawError;
}

bool testImageTracking(CalibratedCamera& camera) {
    const ApriltagFieldLayout layout({{2, 1, Pose3d(2_m, 0_m, 0_m, Rotation3d())}}, 0.1_m);
    ApriltagPoseEstimator estimator(layout);
    CameraDetectionUpdate update{};
    update.objects.resize(1);
    update.objects[0].id = 2;
    update.objects[0].type = CameraDetectionType::Apriltag;
    makeImageCorners(update.objects[0], camera, layout, 1, Pose3d(), 0.1);
    auto tags = estimator.estimateTagPoses(camera, update);
    RobotPoseTracker tracker;
    ApriltagDetectorSettings settings{};
    settings.singleTagPoseAlgorithm = SingleTagPoseAlgorithm::LOWEST_AMBIGUITY;
    const auto tracked = tracker.update("camera", camera, update, tags, settings, estimator);
    return tracked.raw && tracked.filtered &&
           tracked.raw->pose.getTranslation().magnitude().value() < 0.5;
}

bool testSingleTagJitter(CalibratedCamera& camera) {
    using namespace std::chrono_literals;
    const ApriltagFieldLayout layout({{2, 1, Pose3d(1.5_m, 0_m, 0_m, Rotation3d())}}, 0.1_m);
    ApriltagPoseEstimator estimator(layout);
    RobotPoseTracker tracker;
    ApriltagDetectorSettings settings{};
    settings.singleTagPoseAlgorithm = SingleTagPoseAlgorithm::LOWEST_AMBIGUITY;
    CameraDetectionUpdate update{};
    update.objects.resize(1);
    update.objects[0].id = 2;
    update.objects[0].type = CameraDetectionType::Apriltag;
    double rawSum = 0.0, filteredSum = 0.0, rawSquared = 0.0, filteredSquared = 0.0;
    int count = 0, accepted = 0;
    for (int i = 0; i < 180; ++i) {
        update.captureTime = PoseKalmanFilter::TimePoint{50s} + i * 33ms;
        update.timestamp = units::time::second_t(i * 0.033);
        makeImageCorners(update.objects[0], camera, layout, 1, Pose3d(), 0.0);
        for (size_t corner = 0; corner < 4; ++corner) {
            update.objects[0].corners[corner].first += 0.25 * std::sin(i * 2.17 + corner * 1.7);
            update.objects[0].corners[corner].second += 0.25 * std::cos(i * 1.93 + corner * 2.1);
        }
        auto tags = estimator.estimateTagPoses(camera, update);
        const auto result = tracker.update("single", camera, update, tags, settings, estimator);
        if (!result.raw || !result.filtered) return false;
        if (i >= 30) {
            if (result.raw->timestamp == result.filtered->timestamp) ++accepted;
            const double raw = result.raw->pose.getY().value();
            const double filtered = result.filtered->pose.getY().value();
            rawSum += raw;
            filteredSum += filtered;
            rawSquared += raw * raw;
            filteredSquared += filtered * filtered;
            ++count;
        }
    }
    const double rawVariance = rawSquared / count - std::pow(rawSum / count, 2);
    const double filteredVariance = filteredSquared / count - std::pow(filteredSum / count, 2);
    if (accepted < count * 0.8 || filteredVariance >= rawVariance * 0.36) {
        std::cerr << "Single-tag filtered/raw jitter ratio: "
                  << std::sqrt(filteredVariance / rawVariance)
                  << ", raw deviation: " << std::sqrt(rawVariance) << ", accepted: " << accepted
                  << '/' << count << '\n';
        return false;
    }
    return true;
}

bool testSingleTagMotion(CalibratedCamera& camera) {
    using namespace std::chrono_literals;
    const ApriltagFieldLayout layout({{2, 1, Pose3d(1.5_m, 0_m, 0_m, Rotation3d())}}, 0.1_m);
    ApriltagPoseEstimator estimator(layout);
    RobotPoseTracker tracker;
    ApriltagDetectorSettings settings{};
    settings.singleTagPoseAlgorithm = SingleTagPoseAlgorithm::LOWEST_AMBIGUITY;
    CameraDetectionUpdate update{};
    update.objects.resize(1);
    update.objects[0].id = 2;
    update.objects[0].type = CameraDetectionType::Apriltag;
    for (int i = 0; i < 75; ++i) {
        const double actual = 0.02 * std::clamp(i - 15, 0, 30);
        const Pose3d robot(meter_t(actual), 0_m, 0_m, Rotation3d());
        update.captureTime = PoseKalmanFilter::TimePoint{60s} + i * 33ms;
        makeImageCorners(update.objects[0], camera, layout, 1, robot, 0.0);
        for (size_t corner = 0; corner < 4; ++corner) {
            update.objects[0].corners[corner].first += 0.15 * std::sin(i * 2.17 + corner * 1.7);
            update.objects[0].corners[corner].second += 0.15 * std::cos(i * 1.93 + corner * 2.1);
        }
        auto tags = estimator.estimateTagPoses(camera, update);
        const auto result = tracker.update("single", camera, update, tags, settings, estimator);
        if (!result.raw || !result.filtered) return false;
        if ((i == 20 || i == 30 || i == 45 || i == 51 || i == 60) &&
            std::abs(result.filtered->pose.getX().value() - actual) > 0.05) {
            std::cerr << "Single-tag motion error at frame " << i << ": "
                      << result.filtered->pose.getX().value() - actual << '\n';
            return false;
        }
    }
    return true;
}

bool testAdaptiveDelayedReplay() {
    using namespace std::chrono_literals;
    const PoseKalmanFilter::TimePoint start{70s};
    const PoseKalmanFilter::StandardDeviations noise{0.01, 0.01, 0.01, 0.01, 0.01, 0.01};
    PoseKalmanFilter ordered, delayed;
    const auto sample = [](int i) {
        return Pose3d(meter_t(0.01 * i + 0.002 * std::sin(i)), 0_m, 0_m,
                      Rotation3d(0_rad, 0_rad, radian_t(3.12 + 0.01 * i)));
    };
    for (int i = 0; i < 25; ++i) {
        if (!ordered.update(start + i * 33ms, sample(i), noise)) return false;
        if (i != 12 && !delayed.update(start + i * 33ms, sample(i), noise)) return false;
    }
    if (!delayed.update(start + 12 * 33ms, sample(12), noise)) return false;
    const auto expected = ordered.poseAt(start + 24 * 33ms);
    const auto replayed = delayed.poseAt(start + 24 * 33ms);
    return expected && replayed &&
           std::abs(expected->getX().value() - replayed->getX().value()) < 1e-9 &&
           expected->getRotation().getQuaternion().angularDistance(
               replayed->getRotation().getQuaternion()) < 1e-9;
}

bool testBoundedNoiseMotion(const CalibratedCamera& camera) {
    using namespace std::chrono_literals;
    const ApriltagFieldLayout layout({{2, 1, Pose3d(2_m, 0_m, 0_m, Rotation3d())}}, 0.1_m);
    const PoseKalmanFilter::TimePoint start{30s};
    EstimatedRobotPose estimate{
        .pose = Pose3d(),
        .timestamp = 0_s,
        .usedTags = {{CameraDetectionObject{}, 1}},
        .averageTagDistance = 2_m,
    };
    estimate.usedTags[0].detection.id = 2;
    PoseKalmanFilter filter;
    for (int i = 0; i < 40; ++i) {
        const double value = 0.02 * std::clamp(i - 15, 0, 10);
        estimate.pose = Pose3d(meter_t(value), 0_m, 0_m, Rotation3d(0_rad, 0_rad, radian_t(value)));
        makeImageCorners(estimate.usedTags[0].detection, camera, layout, 1, estimate.pose,
                         i < 15 ? 0.0 : 100.0);
        const auto noise = estimatePoseMeasurementNoise(estimate, camera, layout);
        if (!noise || !filter.update(start + i * 33ms, estimate.pose, *noise)) {
            std::cerr << "Bounded-noise measurement rejected at frame " << i << '\n';
            return false;
        }
        if (i == 25 || i == 35) {
            const auto pose = filter.poseAt(start + i * 33ms);
            if (!pose || std::abs(pose->getX().value() - value) > 0.04 ||
                std::abs(pose->getRotation().toRotation2d().value().value() - value) > 0.06) {
                std::cerr << "Bounded-noise error at frame " << i << ": "
                          << (pose ? pose->getX().value() - value : -999.0) << ", yaw: "
                          << (pose ? pose->getRotation().toRotation2d().value().value() - value
                                   : -999.0)
                          << '\n';
                return false;
            }
        }
    }
    return true;
}

bool testFastApproachAndStop(int fps) {
    using namespace std::chrono_literals;
    const PoseKalmanFilter::TimePoint start{40s};
    const PoseKalmanFilter::StandardDeviations noise{0.05, 0.05, 0.05, 0.05, 0.05, 0.05};
    const auto frameTime = std::chrono::microseconds(1'000'000 / fps);
    const double secondsPerFrame = std::chrono::duration<double>(frameTime).count();
    const int warmup = fps / 3;
    const int stopFrame = warmup + fps;
    const int settledFrame = stopFrame + static_cast<int>(std::ceil(0.13 * fps));
    const int lastFrame = stopFrame + static_cast<int>(std::ceil(0.3 * fps));
    PoseKalmanFilter filter;
    for (int i = 0; i <= lastFrame; ++i) {
        const double actual = 1.5 * secondsPerFrame * std::clamp(i - warmup, 0, fps);
        const double measured = actual + (i % 2 ? 0.003 : -0.003);
        const Pose3d pose(meter_t(measured), 0_m, 0_m, Rotation3d());
        const auto timestamp = start + i * frameTime;
        if (!filter.update(timestamp, pose, noise)) {
            std::cerr << "Fast motion measurement rejected at frame " << i << '\n';
            return false;
        }
        if (i == stopFrame - 1 || i == settledFrame || i == lastFrame) {
            const auto filtered = filter.poseAt(timestamp);
            const auto predicted = filter.poseAt(timestamp + 66ms);
            if (!filtered || !predicted || std::abs(filtered->getX().value() - actual) > 0.035 ||
                (i >= settledFrame && std::abs(predicted->getX().value() - actual) > 0.05)) {
                std::cerr << "Fast motion error at frame " << i << ": "
                          << (filtered ? filtered->getX().value() - actual : -999.0)
                          << ", predicted: "
                          << (predicted ? predicted->getX().value() - actual : -999.0) << '\n';
                return false;
            }
        }
    }
    const Pose3d outlier(10_m, 0_m, 0_m, Rotation3d());
    return !filter.update(start + (lastFrame + 1) * frameTime, outlier, noise);
}

bool testTenFpsResponse() {
    using namespace std::chrono_literals;
    PoseKalmanFilter filter;
    const PoseKalmanFilter::TimePoint start{110s};
    const PoseKalmanFilter::StandardDeviations noise{0.02, 0.02, 0.02, 0.02, 0.02, 0.02};
    for (int i = 0; i <= 12; ++i) {
        const double actual = 0.15 * std::clamp(i - 3, 0, 5);
        const auto timestamp = start + i * 100ms;
        if (!filter.update(timestamp, Pose3d(meter_t(actual), 0_m, 0_m, Rotation3d()), noise))
            return false;
        const auto filtered = filter.poseAt(timestamp);
        if (!filtered) return false;
        const double error = std::abs(filtered->getX().value() - actual);
        if ((i == 5 && error > 0.08) || (i >= 6 && error > 0.05)) {
            std::cerr << "10 FPS response error at frame " << i << ": " << error << '\n';
            return false;
        }
        if (i >= 10) {
            const auto predicted = filter.poseAt(timestamp + 50ms);
            if (!predicted || std::abs(predicted->getX().value() - actual) > 0.08) return false;
        }
    }
    return true;
}

int main() {
    ApriltagFieldLayout layout(
        {
            {2, 1, Pose3d(1_m, 0_m, 0.4_m, Rotation3d())},
            {2, 2, Pose3d(1_m, 0.5_m, 0.8_m, Rotation3d())},
        },
        0.1_m);
    Camera camera(CameraSettings{});
    CalibratedCamera calibrated(std::move(camera), Transform3d(), Eigen::Matrix3d::Identity(), {});
    const auto check = [](const char* name, bool passed) {
        if (!passed) std::cerr << name << " failed\n";
        return passed;
    };
    if (!check("Robot serial framing and sync", RobotLinkTest::run()) ||
        !check("Robot reads global settings", RobotLinkTest::testRobotReadsGlobalSettings()) ||
        !check("External pose modes", testExternalPoseModes()) ||
        !check("Kalman filter", testKalmanFilter()) ||
        !check("Low frame-rate stability", testLowFrameRateStability()) ||
        !check("Shared tracker", testSharedTracker(calibrated)) ||
        !check("Rejected tracker frame", testRejectedTrackerFrame(calibrated)) ||
        !check("Measurement noise", testMeasurementNoise(calibrated)) ||
        !check("Measurement noise fallback", testMeasurementNoiseFallback(calibrated)) ||
        !check("Noise bounds", testNoiseBounds(calibrated)) ||
        !check("Ambiguity noise", testAmbiguityNoise(calibrated)) ||
        !check("Ambiguity selection", testAmbiguitySelection(calibrated)) ||
        !check("Recent tag flip resolution", testRecentTagFlip(calibrated)) ||
        !check("Tracker flip seed freshness", testTrackerFlipSeedFreshness(calibrated)) ||
        !check("Known-face flip ignores field facing",
               testKnownFaceFlipDoesNotUseFieldFacing(calibrated)) ||
        !check("Stationary camera keeps tag branch",
               testStationaryCameraKeepsTagBranch(calibrated)) ||
        !check("Real tag flip at half a meter", testRealTagFlipAtHalfMeter(calibrated)) ||
        !check("Central goal face matching", testCentralGoalFaceMatching(calibrated)) ||
        !check("Low measurement noise response", testMeasuredNoiseResponse(calibrated, 0.25)) ||
        !check("High measurement noise response", testMeasuredNoiseResponse(calibrated, 100.0)) ||
        !check("Image tracking", testImageTracking(calibrated)) ||
        !check("Bounded-noise motion", testBoundedNoiseMotion(calibrated)) ||
        !check("Single-tag jitter", testSingleTagJitter(calibrated)) ||
        !check("Single-tag motion", testSingleTagMotion(calibrated)) ||
        !check("Adaptive delayed replay", testAdaptiveDelayedReplay()) ||
        !check("10 FPS response", testTenFpsResponse()) ||
        !check("15 FPS fast motion", testFastApproachAndStop(15)) ||
        !check("30 FPS fast motion", testFastApproachAndStop(30)) ||
        !check("60 FPS fast motion", testFastApproachAndStop(60))) {
        std::cerr << "Shared pose tracking failed\n";
        return 1;
    }
    ApriltagPoseEstimator estimator(layout);
    CameraDetectionUpdate update{};
    update.objects.resize(5);
    update.objects[0].type = CameraDetectionType::ColorBlob;
    update.objects[1].id = 2;
    update.objects[2].id = 2;
    update.objects[3].id = 9;
    update.objects[4].id = 2;

    for (size_t i = 1; i <= 2; ++i) {
        const auto corners = layout.getFieldTagCorners(2, static_cast<uint8_t>(i)).value();
        std::vector<cv::Point3f> objectPoints(corners.begin(), corners.end());
        std::vector<cv::Point2f> imagePoints;
        cv::projectPoints(objectPoints, cv::Vec3d(0.1, 0.2, 0.0), cv::Vec3d(0, 0, 5),
                          calibrated.getCameraMatrix(), calibrated.getDistortionCoeffs(),
                          imagePoints);
        for (size_t corner = 0; corner < 4; ++corner) {
            const auto& point = imagePoints[(corner + 2) % 4];
            update.objects[i].corners[corner] = {point.x, point.y};
        }
    }

    const Transform3d farPose(Translation3d(1_m, 0_m, 0.4_m), Rotation3d());
    const Transform3d nearPose(Translation3d(0.5_m, 0_m, 0.8_m), Rotation3d());
    std::vector<ApriltagPoseEstimate> poses{
        {2, farPose, 1, farPose, 2, 1},
        {2, nearPose, 1, nearPose, 3, 2},
        {9, farPose, 1, farPose, 2, 3},
    };
    poses[0].discriminator = 1;
    poses[1].discriminator = 2;
    poses[2].discriminator = 1;

    if (!hasTags(estimator.estimateLowestAmbiguity(calibrated, update, poses), {{2, 2}}) ||
        !hasTags(estimator.estimateClosestToPose(calibrated, update, {poses[1]}, Pose2d()),
                 {{2, 2}}) ||
        !hasTags(estimator.estimateAveragePose(calibrated, update, poses), {{2, 1}, {2, 2}}) ||
        !hasTags(estimator.estimatePnp(calibrated, update, poses), {{2, 1}, {2, 2}})) {
        std::cerr << "Estimator did not report precisely the tags used in its solution\n";
        return 1;
    }
    estimator.updateRobotOrientation(update.timestamp, Rotation2d());
    if (!hasTags(estimator.estimateDistanceTrigSolve(calibrated, update, poses), {{2, 2}})) {
        std::cerr << "Distance solve reported the wrong detection\n";
        return 1;
    }
    poses[1].discriminator = 0;
    if (!hasTags(estimator.estimateClosestToFloor(calibrated, update, {poses[1]}), {{2, 2}})) {
        std::cerr << "Floor solve did not report its selected field discriminator\n";
        return 1;
    }
}
