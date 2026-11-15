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

using namespace std;
using namespace cv;

int main(int argc, char *argv[])
{
    cout << "Enabling video capture" << endl;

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
    cout << "Detector initialized in "
         << std::fixed << std::setprecision(3) << meter.getTimeSec() << " seconds" << endl;
    meter.reset();

    while (true)
    {
        errno = 0;
        if (!camera.grabFrame())
        {
            cerr << "Failed to grab frame" << endl;
            break;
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
            double fontscale = 1.0;
            int baseline;
            Size textsize = getTextSize(text, fontface, fontscale, 2,
                                        &baseline);
            putText(bgr, text, Point(det->c[0] - textsize.width / 2, det->c[1] + textsize.height / 2),
                    fontface, fontscale, Scalar(0xff, 0x99, 0), 2);
        }
        apriltag_detections_destroy(detections);

        imshow("Tag Detections", bgr);
        if (waitKey(1) >= 0)
            break;
    }

    apriltag_detector_destroy(td);
    tagCircle21h7_destroy(tf);

    return 0;
}