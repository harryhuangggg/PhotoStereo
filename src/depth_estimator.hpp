#pragma once

#include <opencv2/core.hpp>
#include <filesystem>
#include <memory>

class DepthEstimator {
public:
    explicit DepthEstimator(const std::filesystem::path& modelPath);
    ~DepthEstimator();
    DepthEstimator(const DepthEstimator&) = delete;
    DepthEstimator& operator=(const DepthEstimator&) = delete;
    cv::Mat predict(const cv::Mat& bgr);
    int inputWidth() const;
    int inputHeight() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
