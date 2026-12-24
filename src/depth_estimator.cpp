#include "depth_estimator.hpp"
#include <onnxruntime_cxx_api.h>
#include <opencv2/imgproc.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

struct DepthEstimator::Impl {
    Ort::Env env{ORT_LOGGING_LEVEL_WARNING, "photo_stereo"};
    Ort::SessionOptions options;
    Ort::Session session{nullptr};
    std::string inputName;
    std::string outputName;
    std::array<int64_t, 4> inputShape{1, 3, 518, 518};

    explicit Impl(const std::filesystem::path& modelPath) {
        if (!std::filesystem::is_regular_file(modelPath)) {
            throw std::invalid_argument("Model file does not exist: " + modelPath.u8string());
        }
        options.SetIntraOpNumThreads(static_cast<int>(
            std::max(1u, std::min(8u, std::thread::hardware_concurrency()))));
        options.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_ALL);
        session = Ort::Session(env, modelPath.c_str(), options);
        if (session.GetInputCount() != 1 || session.GetOutputCount() != 1) {
            throw std::runtime_error("Expected one RGB input and one depth output (V2 relative model)");
        }
        Ort::AllocatorWithDefaultOptions allocator;
        inputName = session.GetInputNameAllocated(0, allocator).get();
        outputName = session.GetOutputNameAllocated(0, allocator).get();
        auto inputInfo = session.GetInputTypeInfo(0);
        auto tensorInfo = inputInfo.GetTensorTypeAndShapeInfo();
        auto dims = tensorInfo.GetShape();
        if (tensorInfo.GetElementType() != ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT || dims.size() != 4 ||
            (dims[0] > 0 && dims[0] != 1) || (dims[1] > 0 && dims[1] != 3)) {
            throw std::runtime_error("Model must accept float32 NCHW RGB input");
        }
        if (dims[2] > 0) inputShape[2] = dims[2];
        if (dims[3] > 0) inputShape[3] = dims[3];
        if (inputShape[2] > 4096 || inputShape[3] > 4096) {
            throw std::runtime_error("Model input dimensions exceed this demo's limit");
        }
    }
};

DepthEstimator::DepthEstimator(const std::filesystem::path& path)
    : impl_(std::make_unique<Impl>(path)) {}
DepthEstimator::~DepthEstimator() = default;
int DepthEstimator::inputWidth() const { return static_cast<int>(impl_->inputShape[3]); }
int DepthEstimator::inputHeight() const { return static_cast<int>(impl_->inputShape[2]); }

cv::Mat DepthEstimator::predict(const cv::Mat& bgr) {
    if (bgr.empty() || bgr.type() != CV_8UC3) {
        throw std::invalid_argument("Depth estimator expects a nonempty BGR8 image");
    }
    cv::Mat resized, rgb;
    cv::resize(bgr, resized, cv::Size(inputWidth(), inputHeight()), 0, 0, cv::INTER_CUBIC);
    cv::cvtColor(resized, rgb, cv::COLOR_BGR2RGB);
    const size_t plane = static_cast<size_t>(rgb.rows) * rgb.cols;
    std::vector<float> input(3 * plane);
    constexpr std::array<float, 3> mean{0.485f, 0.456f, 0.406f};
    constexpr std::array<float, 3> deviation{0.229f, 0.224f, 0.225f};
    for (int y = 0; y < rgb.rows; ++y) {
        const auto* row = rgb.ptr<cv::Vec3b>(y);
        for (int x = 0; x < rgb.cols; ++x) {
            const size_t index = static_cast<size_t>(y) * rgb.cols + x;
            for (size_t channel = 0; channel < 3; ++channel) {
                input[channel * plane + index] = (row[x][static_cast<int>(channel)] / 255.0f
                    - mean[channel]) / deviation[channel];
            }
        }
    }
    auto memory = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
    auto tensor = Ort::Value::CreateTensor<float>(memory, input.data(), input.size(),
        impl_->inputShape.data(), impl_->inputShape.size());
    const char* inputNames[]{impl_->inputName.c_str()};
    const char* outputNames[]{impl_->outputName.c_str()};
    auto outputs = impl_->session.Run(Ort::RunOptions{nullptr}, inputNames, &tensor, 1, outputNames, 1);
    if (!outputs[0].IsTensor()) throw std::runtime_error("Depth output is not a tensor");
    auto info = outputs[0].GetTensorTypeAndShapeInfo();
    const auto shape = info.GetShape();
    if (info.GetElementType() != ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT ||
        (shape.size() != 3 && shape.size() != 4) || shape[0] != 1 ||
        (shape.size() == 4 && shape[1] != 1)) {
        throw std::runtime_error("Expected float32 depth [1,H,W] or [1,1,H,W]");
    }
    const auto h = shape[shape.size() - 2];
    const auto w = shape.back();
    if (h < 1 || w < 1 || h > 16384 || w > 16384) {
        throw std::runtime_error("Invalid model output dimensions");
    }
    const float* values = outputs[0].GetTensorData<float>();
    for (size_t i = 0; i < info.GetElementCount(); ++i) {
        if (!std::isfinite(values[i])) throw std::runtime_error("Model returned nonfinite depth");
    }
    cv::Mat raw(static_cast<int>(h), static_cast<int>(w), CV_32FC1, const_cast<float*>(values));
    cv::Mat depth;
    cv::resize(raw, depth, bgr.size(), 0, 0, cv::INTER_LINEAR);
    return depth;
}
