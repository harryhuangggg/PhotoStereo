#pragma once

#include "photo_document.hpp"

class DepthEstimator;

struct WindowOptions {
    std::filesystem::path output;
    float strength = 24;
    float focus = 0.5f;
    bool wiggle = false;
    int previewMs = 0;
};

int runPhotoWindow(PhotoDocument photo, DepthEstimator& estimator, const WindowOptions& options);
