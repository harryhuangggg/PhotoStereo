#pragma once

#include "stereo.hpp"
#include <filesystem>

class DepthEstimator;

struct PhotoDocument {
    std::filesystem::path input;
    cv::Mat original;
    cv::Mat depth;
    cv::Mat nearDepth;
    cv::Mat depthColor;
    double inferenceMs = 0;
};

PhotoDocument loadPhoto(DepthEstimator& estimator, const std::filesystem::path& input);
cv::Mat makeComparison(const PhotoDocument& photo, const StereoImages& stereo);
void savePhoto(const PhotoDocument& photo, const StereoImages& stereo,
               const std::filesystem::path& directory, float strength, float focus);

// Atomically reserve a fresh directory; never overwrite an earlier export.
std::filesystem::path createExportDirectory(const std::filesystem::path& parent,
                                            const std::filesystem::path& input);
