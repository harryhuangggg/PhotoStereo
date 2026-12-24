#pragma once

#include <opencv2/core.hpp>

struct StereoImages {
    cv::Mat left;
    cv::Mat right;
    cv::Mat anaglyph;
    cv::Mat sideBySide;
};

// nearDepth is CV_32FC1 in [0,1]; larger means closer.
// strength is the maximum inter-eye displacement in pixels.
StereoImages makeStereo(const cv::Mat& bgr, const cv::Mat& nearDepth,
                        float strength, float focus = 0.5f);

// Position in [-1,1]: -1 right eye, 0 original camera, +1 left eye.
cv::Mat renderView(const cv::Mat& bgr, const cv::Mat& nearDepth,
                   float strength, float focus, float position);
