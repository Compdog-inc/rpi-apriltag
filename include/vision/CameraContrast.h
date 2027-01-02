#pragma once

#include <opencv2/core.hpp>

inline void applyCameraContrast(cv::Mat& frame, double contrast) {
    if (contrast == 1.0) return;
    frame.convertTo(frame, frame.type(), contrast, 127.5 * (1.0 - contrast));
}
