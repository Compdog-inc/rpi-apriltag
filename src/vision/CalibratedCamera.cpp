#include "vision/CalibratedCamera.h"

#include <memory>
#include <numbers>
#include <opencv2/opencv.hpp>
#include <stdexcept>

#include "math/util/MathUtils.h"

CalibratedCamera::CalibratedCamera(Camera&& camera, Transform3d robotToCamera,
                                   Eigen::Matrix3d cameraMatrix,
                                   std::array<double, 8> distortionCoeffs)
    : camera(std::move(camera)), robotToCamera(robotToCamera) {
    this->cameraMatrix = cv::Mat(3, 3, CV_64F);
    cameraMatrix.transposeInPlace();
    std::memcpy(this->cameraMatrix.data, cameraMatrix.data(), 9 * sizeof(double));

    this->distortionCoeffs = cv::Mat(1, 8, CV_64F);
    std::memcpy(this->distortionCoeffs.data, distortionCoeffs.data(), 8 * sizeof(double));
    calibrated = true;

    tagFamily = tagCircle21h7_create();
    detector = apriltag_detector_create();
    if (tagFamily == nullptr || detector == nullptr) {
        if (detector != nullptr) apriltag_detector_destroy(detector);
        if (tagFamily != nullptr) tagCircle21h7_destroy(tagFamily);
        detector = nullptr;
        tagFamily = nullptr;
        throw std::runtime_error("Unable to allocate the AprilTag detector");
    }

    errno = 0;
    apriltag_detector_add_family_bits(detector, tagFamily, 0);
    if (errno == ENOMEM) {
        apriltag_detector_destroy(detector);
        tagCircle21h7_destroy(tagFamily);
        detector = nullptr;
        tagFamily = nullptr;
        throw std::runtime_error("Unable to allocate AprilTag detector family data");
    }

    detector->quad_decimate = detectorSettings.decimate;
    detector->quad_sigma = detectorSettings.blur;
    detector->nthreads = detectorSettings.threads;
    detector->debug = false;
    detector->refine_edges = detectorSettings.refineEdges;
    logger->info("Initialized per-camera AprilTag detector");
}

CalibratedCamera::CalibratedCamera(Camera&& camera, Transform3d robotToCamera)
    : CalibratedCamera(std::move(camera), robotToCamera, Eigen::Matrix3d::Identity(), {}) {
    calibrated = false;
}

CalibratedCamera::~CalibratedCamera() {
    if (detector != nullptr) apriltag_detector_destroy(detector);
    if (tagFamily != nullptr) tagCircle21h7_destroy(tagFamily);
}

Eigen::Matrix3d CalibratedCamera::createCameraMatrix(double fx, double fy, double cx, double cy) {
    return Eigen::Matrix3d{{fx, 0, cx}, {0, fy, cy}, {0, 0, 1}};
}

void CalibratedCamera::setCameraMatrix(const Eigen::Matrix3d& matrix) {
    Eigen::Matrix3d transposed = matrix.transpose();
    if (cameraMatrix.empty()) cameraMatrix = cv::Mat(3, 3, CV_64F);
    std::memcpy(cameraMatrix.data, transposed.data(), 9 * sizeof(double));
}

void CalibratedCamera::setCalibration(const std::optional<CameraCalibration>& calibration) {
    if (!calibration) {
        calibrated = false;
        return;
    }
    setCameraMatrix(
        createCameraMatrix(calibration->fx, calibration->fy, calibration->cx, calibration->cy));
    std::memcpy(distortionCoeffs.data, calibration->distortion.data(), 8 * sizeof(double));
    calibrated = true;
}

static void populateObjectAngles(const CalibratedCamera& camera, double x, double y, radian_t& yaw,
                                 radian_t& pitch, Rotation3d& centerYawPitch) {
    double nx, ny;
    if (camera.hasCalibration()) {
        std::vector<cv::Point2d> src{cv::Point2d(x, y)}, undistorted;
        cv::undistortPoints(src, undistorted, camera.getCameraMatrix(),
                            camera.getDistortionCoeffs());
        nx = undistorted[0].x;
        ny = undistorted[0].y;
    } else {
        const double scale = std::max<int>(1, std::max(camera.getWidth(), camera.getHeight()));
        nx = (x - camera.getWidth() / 2.0) / scale;
        ny = (y - camera.getHeight() / 2.0) / scale;
    }

    radian_t yawCenter = radian_t(std::atan2(nx, 1.0));
    radian_t pitchCenter = radian_t(std::atan2(ny, std::hypot(nx, 1.0)));

    Rotation3d targetRot(0_rad, pitchCenter, yawCenter);
    centerYawPitch = targetRot;

    double cx = camera.getCursor().first;
    double cy = camera.getCursor().second;

    radian_t cursorYawAngle = radian_t(std::atan2(cx, 1.0));
    radian_t cursorPitchAngle = radian_t(std::atan2(cy, std::hypot(cx, 1.0)));

    Rotation3d cursorRot(0_rad, cursorPitchAngle, cursorYawAngle);
    Rotation3d relativeRot = targetRot - cursorRot;

    yaw = relativeRot.z();
    pitch = relativeRot.y();
}

static CameraDetectionUpdate createCameraDetectionUpdate(const CalibratedCamera& camera,
                                                         zarray_t* detections,
                                                         units::time::second_t timestamp,
                                                         cv::Mat bgrFrame, double decisionMargin) {
    CameraDetectionUpdate update;
    update.timestamp = timestamp;
    update.bgrFrame = bgrFrame;

    for (int i = 0; i < zarray_size(detections); i++) {
        apriltag_detection_t* det;
        zarray_get(detections, i, &det);

        if (det->decision_margin < decisionMargin) continue;

        const std::unordered_set<uint8_t>& tagIdFilter = camera.getTagIdFilter();
        if (!tagIdFilter.empty() && !tagIdFilter.contains(det->id)) {
            continue;  // Skip this tag if it's not in the filter
        }

        CameraDetectionObject obj;
        obj.id = det->id;
        obj.type = CameraDetectionType::Apriltag;
        obj.confidence = 1.0;

        populateObjectAngles(camera, det->c[0], det->c[1], obj.yaw, obj.pitch, obj.centerYawPitch);

        for (int j = 0; j < 4; j++) {
            obj.corners[j] = {det->p[3 - j][0], det->p[3 - j][1]};
        }

        obj.roll = 0_rad;
        obj.area =
            calculateQuadrilateralArea(obj.corners) / (camera.getWidth() * camera.getHeight());

        update.objects.push_back(obj);
    }

    return update;
}

std::optional<CameraDetectionUpdate> CalibratedCamera::waitForUpdate() {
    if (!isConnected()) {
        return std::nullopt;
    }

    errno = 0;
    const auto captureStart = std::chrono::steady_clock::now();
    const auto frame = camera.getNewFrame(std::chrono::milliseconds(5000));
    const auto detectionStart = std::chrono::steady_clock::now();
    if (!frame) {
        logger->error("Failed to receive a new camera frame within 5 seconds");
        return std::nullopt;
    }

    const auto captureTime = frame->timestamp;

    cv::Mat* gray;
    try {
        gray = &camera.getGrayFrame();
    } catch (const std::exception& e) {
        logger->error("Failed to retrieve frame: {}", e.what());
        return std::nullopt;
    }

    // Make an image_u8_t header for the Mat data
    image_u8_t im = {gray->cols, gray->rows, gray->cols, gray->data};

    detector->quad_decimate = detectorSettings.decimate;
    detector->quad_sigma = detectorSettings.blur;
    detector->nthreads = detectorSettings.threads;
    detector->refine_edges = detectorSettings.refineEdges;

    zarray_t* rawDetections = apriltag_detector_detect(detector, &im);

    if (errno == EAGAIN) {
        throw std::runtime_error("Unable to start the requested AprilTag detector threads");
    }
    std::unique_ptr<zarray_t, decltype(&apriltag_detections_destroy)> detections(
        rawDetections, &apriltag_detections_destroy);

    lastUpdateTimestampUs =
        std::chrono::duration_cast<std::chrono::microseconds>(captureTime.time_since_epoch())
            .count();
    units::time::second_t timestampSeconds = units::time::second_t(
        std::chrono::duration<double>(captureTime.time_since_epoch()).count());

    cv::Mat* bgr;
    try {
        bgr = &camera.getBgrFrame();
    } catch (const std::exception& e) {
        logger->error("Failed to retrieve frame: {}", e.what());
        return std::nullopt;
    }

    auto update = createCameraDetectionUpdate(*this, detections.get(), timestampSeconds, *bgr,
                                              detectorSettings.decisionMargin);
    update.captureTime = captureTime;
    update.captureMs =
        std::chrono::duration<double, std::milli>(detectionStart - captureStart).count();
    update.grabMs = frame->grabMs;
    update.detectionMs =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - detectionStart)
            .count();

    return update;
}

int64_t CalibratedCamera::getLastUpdateTimestamp() const {
    return lastUpdateTimestampUs;
}

bool CalibratedCamera::isConnected() {
    return camera.isOpened();
}

degree_t CalibratedCamera::getFovX() const {
    return degree_t(
        2.0 *
        std::atan2(static_cast<double>(camera.getWidth()) / 2.0, cameraMatrix.at<double>(0, 0)) *
        180.0 / std::numbers::pi);
}

degree_t CalibratedCamera::getFovY() const {
    return degree_t(
        2.0 *
        std::atan2(static_cast<double>(camera.getHeight()) / 2.0, cameraMatrix.at<double>(1, 1)) *
        180.0 / std::numbers::pi);
}

int16_t CalibratedCamera::getWidth() const {
    return camera.getWidth();
}

int16_t CalibratedCamera::getHeight() const {
    return camera.getHeight();
}