#include <iostream>
#include <iomanip>

#include <opencv2/opencv.hpp>

extern "C"
{
#include <apriltag.h>
#include <tagCircle21h7.h>
}

#include "platform.h"
#include "camera.h"

#include "mjpeg/MJPEGWriter.h"

#include <App.h>
#include "aio/AsyncFileStreamer.h"

#include <string>

using namespace std::string_literals;

using namespace std;
using namespace cv;

constexpr int STREAM_WIDTH = 640;
constexpr int STREAM_HEIGHT = 480;
constexpr int STREAM_FRAMERATE = 30;

int main(int argc, char *argv[])
{
    cv::Mat noCameraFrame = cv::Mat(STREAM_HEIGHT, STREAM_WIDTH, CV_8UC3, cv::Scalar(0, 0, 0));
    cv::putText(noCameraFrame, "No camera detected", cv::Point(50, STREAM_HEIGHT / 2), cv::FONT_HERSHEY_SIMPLEX, 1.0, cv::Scalar(0, 0, 255), 2);

    std::thread webServerThread([]()
                                { 
            constexpr int port = 5800;
            std::string root = "E:/GitHub/rpi-apriltag/web";

            AsyncFileStreamer asyncFileStreamer(root);

            uWS::App().get("/*", [&asyncFileStreamer](auto *res, auto *req)
                                                 {
                asyncFileStreamer.streamFile(res, req); })
                                        .listen(port, [port, root](auto *token)
                                                {
                if (token) {
                    std::cout << "Serving " << root << " over HTTP a " << port << std::endl;
                } }).run(); });

    MJPEGWriter stream(5801);
    stream.write(noCameraFrame);
    stream.start();
    std::cout << "MJPEG server started on port 5801" << std::endl;

    std::cout << "Enabling video capture" << std::endl;

    TickMeter meter;
    meter.start();

    // Initialize camera
    Camera camera({
        .device = platform::getAvailableCameras()[0],
        .modeIndex = 0,
        .autoExposure = false,
        .exposure = -9,
        .backlightCompensation = BacklightCompensation::HIGH,
        .brightness = 0,
        .gain = 30,
    });

    if (!camera.isOpened())
    {
        cerr << "Couldn't open video capture device" << endl;
        return -1;
    }

    // Initialize tag detector
    apriltag_family_t *tf = tagCircle21h7_create();
    apriltag_detector_t *td = apriltag_detector_create();
    apriltag_detector_add_family_bits(td, tf, 0);

    if (errno == ENOMEM)
    {
        printf("Unable to add family to detector due to insufficient memory to allocate the tag-family decoder with a maximum hamming value of 0.\n");
        exit(-1);
    }

    td->quad_decimate = 1.0;
    td->quad_sigma = 0.0;
    td->nthreads = 4;
    td->debug = false;
    td->refine_edges = true;

    meter.stop();
    std::cout << "Detector initialized in "
              << std::fixed << std::setprecision(3) << meter.getTimeSec() << " seconds" << std::endl;
    meter.reset();

    auto startTime = std::chrono::high_resolution_clock::now();
    while (true)
    {
        errno = 0;
        if (!camera.grabFrame())
        {
            std::cerr << "Failed to grab frame" << std::endl;
            stream.write(noCameraFrame);
            Sleep(1000 / STREAM_FRAMERATE);
            continue;
        }

        cv::Mat &gray = camera.getGrayFrame();

        // Make an image_u8_t header for the Mat data
        image_u8_t im = {gray.cols, gray.rows, gray.cols, gray.data};

        zarray_t *detections = apriltag_detector_detect(td, &im);

        if (errno == EAGAIN)
        {
            printf("Unable to create the %d threads requested.\n", td->nthreads);
            exit(-1);
        }

        cv::Mat &bgr = camera.getBgrFrame();

        // Draw detection outlines
        for (int i = 0; i < zarray_size(detections); i++)
        {
            apriltag_detection_t *det;
            zarray_get(detections, i, &det);

            if (det->decision_margin < 30)
                continue;

            line(bgr, Point(det->p[0][0], det->p[0][1]),
                 Point(det->p[1][0], det->p[1][1]),
                 Scalar(0, 0xff, 0), 2);
            line(bgr, Point(det->p[0][0], det->p[0][1]),
                 Point(det->p[3][0], det->p[3][1]),
                 Scalar(0, 0, 0xff), 2);
            line(bgr, Point(det->p[1][0], det->p[1][1]),
                 Point(det->p[2][0], det->p[2][1]),
                 Scalar(0xff, 0, 0), 2);
            line(bgr, Point(det->p[2][0], det->p[2][1]),
                 Point(det->p[3][0], det->p[3][1]),
                 Scalar(0xff, 0, 0), 2);

            stringstream ss;
            ss << det->id;
            String text = ss.str();
            int fontface = FONT_HERSHEY_SCRIPT_SIMPLEX;
            double fontscale = 1.2;
            int baseline;
            Size textsize = getTextSize(text, fontface, fontscale, 2,
                                        &baseline);
            cv::putText(bgr, text, Point(det->c[0] - textsize.width / 2, det->c[1] + textsize.height / 2),
                        fontface, fontscale, Scalar(0xff, 0x99, 0), 2);
        }
        apriltag_detections_destroy(detections);

        auto currentTime = std::chrono::high_resolution_clock::now();
        std::chrono::duration<double> elapsed = currentTime - startTime;
        if (elapsed > std::chrono::duration<double>(1.0 / STREAM_FRAMERATE))
        {
            startTime = currentTime;
            stream.write(bgr);
        }
    }

    stream.stop();

    apriltag_detector_destroy(td);
    tagCircle21h7_destroy(tf);

    webServerThread.join();

    return 0;
}