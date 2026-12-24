#include "stereo.hpp"
#include <opencv2/imgproc.hpp>
#include <opencv2/photo.hpp>
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace {
void validateProjection(const cv::Mat& bgr, const cv::Mat& nearDepth,
                        float strength, float focus) {
    if (bgr.empty() || bgr.type() != CV_8UC3 ||
        nearDepth.type() != CV_32FC1 || nearDepth.size() != bgr.size()) {
        throw std::invalid_argument("Expected BGR8 image and same-sized float depth");
    }
    if (!std::isfinite(strength) || strength < 0 || strength > bgr.cols ||
        !std::isfinite(focus) || focus < 0 || focus > 1 ||
        !cv::checkRange(nearDepth, true, nullptr, 0, 1.000001)) {
        throw std::invalid_argument("Depth/focus must be finite in [0,1]; strength in [0,width]");
    }
}

cv::Mat renderEye(const cv::Mat& bgr, const cv::Mat& depth,
                  float strength, float focus, float direction) {
    if (strength == 0 || direction == 0) return bgr.clone();
    cv::Mat rendered = cv::Mat::zeros(bgr.size(), CV_8UC3);
    cv::Mat occupied(bgr.size(), CV_8UC1, cv::Scalar(255));
    cv::Mat nearest(bgr.size(), CV_32FC1, cv::Scalar(-1));
    for (int y = 0; y < bgr.rows; ++y) {
        const auto* pixels = bgr.ptr<cv::Vec3b>(y);
        const auto* nearValues = depth.ptr<float>(y);
        auto* out = rendered.ptr<cv::Vec3b>(y);
        auto* z = nearest.ptr<float>(y);
        auto* holes = occupied.ptr<unsigned char>(y);
        for (int x = 0; x < bgr.cols; ++x) {
            const float value = nearValues[x];
            const int targetX = static_cast<int>(std::lround(
                x + direction * 0.5f * strength * (value - focus)));
            if (targetX >= 0 && targetX < bgr.cols && value >= z[targetX]) {
                z[targetX] = value;
                out[targetX] = pixels[x];
                holes[targetX] = 0;
            }
        }
    }
    const int holes = cv::countNonZero(occupied);
    if (holes == bgr.rows * bgr.cols) {
        throw std::invalid_argument("Displacement leaves no visible pixels; reduce strength");
    }
    if (holes > 0) {
        cv::Mat filled;
        cv::inpaint(rendered, occupied, filled, 3, cv::INPAINT_TELEA);
        return filled;
    }
    return rendered;
}
}

cv::Mat renderView(const cv::Mat& bgr, const cv::Mat& nearDepth,
                   float strength, float focus, float position) {
    validateProjection(bgr, nearDepth, strength, focus);
    if (!std::isfinite(position) || position < -1 || position > 1) {
        throw std::invalid_argument("View position must be finite in [-1,1]");
    }
    return renderEye(bgr, nearDepth, strength, focus, position);
}

StereoImages makeStereo(const cv::Mat& bgr, const cv::Mat& nearDepth,
                        float strength, float focus) {
    validateProjection(bgr, nearDepth, strength, focus);
    StereoImages output;
    output.left = renderEye(bgr, nearDepth, strength, focus, 1);
    output.right = renderEye(bgr, nearDepth, strength, focus, -1);
    std::vector<cv::Mat> leftChannels, rightChannels;
    cv::split(output.left, leftChannels);
    cv::split(output.right, rightChannels);
    // OpenCV uses BGR: cyan from right eye, red from left eye.
    std::vector<cv::Mat> channels{rightChannels[0], rightChannels[1], leftChannels[2]};
    cv::merge(channels, output.anaglyph);
    cv::hconcat(output.left, output.right, output.sideBySide);
    return output;
}
