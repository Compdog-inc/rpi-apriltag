#include "vision/CalibratedCamera.h"

#include <opencv2/opencv.hpp>
#include "math/util/MathUtils.h"

#include <numbers>

extern "C"
{
#include <apriltag.h>
#include <tagCircle21h7.h>
}

#include <string>
#include <iostream>
#include <iomanip>

static apriltag_detector_t *createTagDetector()
{
    static apriltag_detector_t *td = nullptr;
    if (td != nullptr)
    {
        return td;
    }

    // Initialize tag detector
    auto logger = Logger::get("CalibratedCamera");

    logger->info("Initializing apriltag detector");

    cv::TickMeter meter;
    meter.start();

    apriltag_family_t *tf = tagCircle21h7_create();
    td = apriltag_detector_create();
    apriltag_detector_add_family_bits(td, tf, 0);

    if (errno == ENOMEM)
    {
        logger->error("Unable to add family to detector due to insufficient memory to allocate the tag-family decoder with a maximum hamming value of 0.");
        exit(-1);
    }

    td->quad_decimate = 1.0;
    td->quad_sigma = 0.0;
    td->nthreads = 4;
    td->debug = false;
    td->refine_edges = true;

    meter.stop();
    logger->info("Detector initialized in {:.3f} seconds", meter.getTimeSec());
    return td;
}

CalibratedCamera::CalibratedCamera(Camera &&camera, Transform3d robotToCamera,
                                   Eigen::Matrix3d cameraMatrix,
                                   std::array<double, 8> distortionCoeffs)
    : camera(std::move(camera)), robotToCamera(robotToCamera)
{
    this->cameraMatrix = cv::Mat(3, 3, CV_64F);
    cameraMatrix.transposeInPlace();
    std::memcpy(this->cameraMatrix.data, cameraMatrix.data(), 9 * sizeof(double));

    this->distortionCoeffs = cv::Mat(1, 8, CV_64F);
    std::memcpy(this->distortionCoeffs.data, distortionCoeffs.data(), 8 * sizeof(double));
}

Eigen::Matrix3d CalibratedCamera::createCameraMatrix(double fx, double fy, double cx, double cy)
{
    return Eigen::Matrix3d{{fx, 0, cx}, {0, fy, cy}, {0, 0, 1}};
}

static void populateObjectAngles(const CalibratedCamera &camera, double x, double y, radian_t &yaw,
                                 radian_t &pitch, Rotation3d &centerYawPitch)
{
    std::vector<cv::Point2d> src{cv::Point2d(x, y)};
    std::vector<cv::Point2d> undistorted;

    cv::undistortPoints(src, undistorted, camera.getCameraMatrix(), camera.getDistortionCoeffs());

    double nx = undistorted[0].x;
    double ny = undistorted[0].y;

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

static CameraDetectionUpdate createCameraDetectionUpdate(const CalibratedCamera &camera,
                                                         zarray_t *detections, units::time::second_t timestamp, cv::Mat bgrFrame)
{
    CameraDetectionUpdate update;
    update.timestamp = timestamp;
    update.bgrFrame = bgrFrame;

    for (int i = 0; i < zarray_size(detections); i++)
    {
        apriltag_detection_t *det;
        zarray_get(detections, i, &det);

        if (det->decision_margin < 30)
            continue;

        const std::unordered_set<uint8_t> &tagIdFilter = camera.getTagIdFilter();
        if (!tagIdFilter.empty() && !tagIdFilter.contains(det->id))
        {
            continue; // Skip this tag if it's not in the filter
        }

        CameraDetectionObject obj;
        obj.id = det->id;
        obj.type = CameraDetectionType::Apriltag;
        obj.confidence = 1.0;

        populateObjectAngles(camera, det->c[0], det->c[1], obj.yaw, obj.pitch, obj.centerYawPitch);

        for (int j = 0; j < 4; j++)
        {
            obj.corners[j] = {det->p[3 - j][0], det->p[3 - j][1]};
        }

        obj.roll = 0_rad;
        obj.area = calculateQuadrilateralArea(obj.corners) / (camera.getWidth() * camera.getHeight());

        update.objects.push_back(obj);
    }

    return update;
}

std::optional<CameraDetectionUpdate> CalibratedCamera::waitForUpdate()
{
    if (!isConnected())
    {
        return std::nullopt;
    }

    errno = 0;
    if (!camera.grabFrame())
    {
        logger->error("Failed to grab frame");
        return std::nullopt;
    }

    auto timestamp = std::chrono::high_resolution_clock::now();

    cv::Mat *gray;
    try
    {
        gray = &camera.getGrayFrame();
    }
    catch (const cv::Exception &e)
    {
        logger->error("Failed to retrieve frame: {}", e.what());
        return std::nullopt;
    }

    // Make an image_u8_t header for the Mat data
    image_u8_t im = {gray->cols, gray->rows, gray->cols, gray->data};

    apriltag_detector_t *td = createTagDetector();

    zarray_t *detections = apriltag_detector_detect(td, &im);

    if (errno == EAGAIN)
    {
        logger->error("Unable to create the {} threads requested.", td->nthreads);
        exit(-1);
    }

    lastUpdateTimestampUs = std::chrono::duration_cast<std::chrono::microseconds>(timestamp.time_since_epoch()).count();
    units::time::second_t timestampSeconds = units::time::second_t(std::chrono::duration_cast<std::chrono::seconds>(timestamp.time_since_epoch()).count());

    cv::Mat *bgr;
    try
    {
        bgr = &camera.getBgrFrame();
    }
    catch (const cv::Exception &e)
    {
        logger->error("Failed to retrieve frame: {}", e.what());
        return std::nullopt;
    }

    auto update = createCameraDetectionUpdate(*this, detections, timestampSeconds, *bgr);
    apriltag_detections_destroy(detections);

    return update;
}

int64_t CalibratedCamera::getLastUpdateTimestamp() const
{
    return lastUpdateTimestampUs;
}

bool CalibratedCamera::isConnected()
{
    return camera.isOpened();
}

degree_t CalibratedCamera::getFovX() const
{
    return degree_t(2.0 *
                    std::atan2(static_cast<double>(camera.getWidth()) / 2.0,
                               cameraMatrix.at<double>(0, 0)) *
                    180.0 / std::numbers::pi);
}

degree_t CalibratedCamera::getFovY() const
{
    return degree_t(2.0 *
                    std::atan2(static_cast<double>(camera.getHeight()) / 2.0,
                               cameraMatrix.at<double>(1, 1)) *
                    180.0 / std::numbers::pi);
}

int16_t CalibratedCamera::getWidth() const
{
    return camera.getWidth();
}

int16_t CalibratedCamera::getHeight() const
{
    return camera.getHeight();
}