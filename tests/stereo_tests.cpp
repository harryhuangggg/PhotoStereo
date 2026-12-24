#include "stereo.hpp"
#include <opencv2/imgproc.hpp>
#include <cmath>
#include <functional>
#include <iostream>
#include <limits>
#include <stdexcept>

void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

void rejects(const std::function<void()>& run) {
    bool rejected = false;
    try { run(); } catch (const std::invalid_argument&) { rejected = true; }
    require(rejected, "invalid input must be rejected");
}

int main() {
    try {
        cv::Mat image(32, 64, CV_8UC3);
        cv::RNG rng(42);
        rng.fill(image, cv::RNG::UNIFORM, 0, 256);
        cv::Mat depth(image.size(), CV_32FC1, cv::Scalar(0.8f));
        auto zero = makeStereo(image, depth, 0);
        require(cv::norm(zero.left, image, cv::NORM_INF) == 0, "zero: left differs");
        require(cv::norm(zero.right, image, cv::NORM_INF) == 0, "zero: right differs");
        require(zero.sideBySide.cols == 2 * image.cols, "SBS dimensions");
        auto focus = makeStereo(image, depth, 16, 0.8f);
        require(cv::norm(focus.left, image, cv::NORM_INF) == 0, "focus plane moved");

        // A near object must shift right in the left image and left in the right.
        cv::Mat markers = cv::Mat::zeros(24, 64, CV_8UC3);
        cv::Mat planes(markers.size(), CV_32FC1, cv::Scalar(0.5f));
        cv::rectangle(markers, cv::Rect(26, 6, 8, 12), cv::Scalar(30, 160, 240), cv::FILLED);
        planes(cv::Rect(26, 6, 8, 12)).setTo(1.0f);
        auto shifted = makeStereo(markers, planes, 16);
        require(shifted.left.at<cv::Vec3b>(12, 37) == cv::Vec3b(30, 160, 240), "near left shift");
        require(shifted.right.at<cv::Vec3b>(12, 22) == cv::Vec3b(30, 160, 240), "near right shift");
        require(cv::norm(shifted.left, shifted.right, cv::NORM_L1) > 0, "views must differ");
        require(cv::norm(renderView(markers, planes, 16, 0.5f, 0), markers, cv::NORM_INF) == 0,
                "center viewpoint must preserve the original exactly");
        require(cv::norm(renderView(markers, planes, 16, 0.5f, 1), shifted.left, cv::NORM_INF) == 0,
                "positive viewpoint must match the left image");
        require(cv::norm(renderView(markers, planes, 16, 0.5f, -1), shifted.right, cv::NORM_INF) == 0,
                "negative viewpoint must match the right image");
        require(cv::norm(renderView(markers, planes, 0, 0.5f, -1), markers, cv::NORM_INF) == 0,
                "zero strength must preserve all viewpoints");
        auto focused = renderView(markers, planes, 16, 1.0f, 1);
        require(focused.at<cv::Vec3b>(12, 33) == cv::Vec3b(30, 160, 240),
                "changing focus must anchor the foreground at its original position");
        rejects([&] { renderView(markers, planes, 16, 0.5f, 1.1f); });
        rejects([&] { renderView(markers, planes, 16, 0.5f, std::numeric_limits<float>::quiet_NaN()); });
        for (int y = 0; y < markers.rows; ++y) {
            for (int x = 0; x < markers.cols; ++x) {
                auto a = shifted.anaglyph.at<cv::Vec3b>(y, x);
                auto l = shifted.left.at<cv::Vec3b>(y, x);
                auto r = shifted.right.at<cv::Vec3b>(y, x);
                require(a[0] == r[0] && a[1] == r[1] && a[2] == l[2], "anaglyph channels");
            }
        }

        // Foreground wins when foreground and background land on the same pixel.
        cv::Mat overlap(12, 32, CV_8UC3, cv::Scalar(10, 20, 30));
        cv::Mat overlapDepth(overlap.size(), CV_32FC1, cv::Scalar(0.5f));
        overlap.col(12).setTo(cv::Scalar(80, 90, 100));
        overlapDepth.col(12).setTo(1.0f);
        auto occlusion = makeStereo(overlap, overlapDepth, 16);
        require(occlusion.left.at<cv::Vec3b>(6, 16) == cv::Vec3b(80, 90, 100), "occlusion ordering");
        rejects([&] { makeStereo(cv::Mat(), depth, 8); });
        rejects([&] { makeStereo(image, depth(cv::Rect(0, 0, 8, 8)), 8); });
        rejects([&] { makeStereo(image, depth, -1); });
        rejects([&] { makeStereo(image, depth, 8, 2); });
        rejects([&] { makeStereo(image, depth, std::numeric_limits<float>::infinity()); });
        depth.at<float>(0, 0) = std::numeric_limits<float>::quiet_NaN();
        rejects([&] { makeStereo(image, depth, 8); });
        std::cout << "PASS: zero disparity, focus, stereo direction, viewpoints, occlusion, channels, invalid inputs\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "FAIL: " << e.what() << '\n';
        return 1;
    }
}
