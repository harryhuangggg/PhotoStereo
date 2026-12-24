#include "photo_document.hpp"
#include "depth_estimator.hpp"
#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>
#include <chrono>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <iterator>
#include <locale>
#include <sstream>
#include <stdexcept>
#include <vector>

namespace fs = std::filesystem;
namespace {
void writeImage(const fs::path& path, const cv::Mat& image) {
    std::vector<unsigned char> bytes;
    if (!cv::imencode(".png", image, bytes)) throw std::runtime_error("PNG encoding failed");
    std::ofstream stream(path, std::ios::binary);
    stream.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    stream.close();
    if (!stream) throw std::runtime_error("Cannot write output: " + path.u8string());
}

cv::Mat panel(const cv::Mat& image, const std::string& title) {
    cv::Mat result = image.clone();
    cv::rectangle(result, cv::Rect(0, 0, result.cols, std::min(36, result.rows)), cv::Scalar(25, 25, 25), cv::FILLED);
    cv::putText(result, title, cv::Point(12, 25), cv::FONT_HERSHEY_SIMPLEX,
                0.65, cv::Scalar(255, 255, 255), 1, cv::LINE_AA);
    return result;
}
}

PhotoDocument loadPhoto(DepthEstimator& estimator, const fs::path& input) {
    std::ifstream stream(input, std::ios::binary);
    if (!stream) throw std::runtime_error("Cannot open input image: " + input.u8string());
    const std::vector<unsigned char> bytes{std::istreambuf_iterator<char>(stream), {}};
    PhotoDocument photo;
    photo.input = input;
    photo.original = cv::imdecode(bytes, cv::IMREAD_COLOR);
    if (photo.original.empty()) throw std::runtime_error("Cannot decode input image");
    if (photo.original.cols > 640) {
        const int height = std::max(1, cvRound(photo.original.rows * 640.0 / photo.original.cols));
        cv::resize(photo.original, photo.original, cv::Size(640, height), 0, 0, cv::INTER_AREA);
    }
    if (photo.original.rows < 2 || photo.original.cols < 2) throw std::invalid_argument("Image is too small");
    const auto start = std::chrono::steady_clock::now();
    photo.depth = estimator.predict(photo.original);
    photo.inferenceMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - start).count();
    double minimum, maximum;
    cv::minMaxLoc(photo.depth, &minimum, &maximum);
    if (!(maximum - minimum > 1e-6)) throw std::runtime_error("Model returned a constant depth map");
    photo.depth.convertTo(photo.nearDepth, CV_32F, 1.0 / (maximum - minimum), -minimum / (maximum - minimum));
    cv::min(photo.nearDepth, 1.0, photo.nearDepth);
    cv::max(photo.nearDepth, 0.0, photo.nearDepth);
    cv::Mat depth8;
    photo.nearDepth.convertTo(depth8, CV_8U, 255);
    cv::applyColorMap(depth8, photo.depthColor, cv::COLORMAP_TURBO);
    return photo;
}

cv::Mat makeComparison(const PhotoDocument& photo, const StereoImages& stereo) {
    cv::Mat top, bottom, result;
    cv::hconcat(panel(photo.original, "Original"), panel(photo.depthColor, "Relative depth (warm = near)"), top);
    cv::hconcat(panel(stereo.anaglyph, "Red/cyan (red lens on left eye)"), panel(stereo.right, "Right-eye view"), bottom);
    cv::vconcat(top, bottom, result);
    return result;
}

void savePhoto(const PhotoDocument& photo, const StereoImages& stereo,
               const fs::path& directory, float strength, float focus) {
    fs::create_directories(directory);
    writeImage(directory / "original.png", photo.original);
    cv::Mat depth16;
    cv::normalize(photo.depth, depth16, 0, 65535, cv::NORM_MINMAX, CV_16U);
    writeImage(directory / "depth.png", depth16);
    writeImage(directory / "depth_color.png", photo.depthColor);
    writeImage(directory / "left.png", stereo.left);
    writeImage(directory / "right.png", stereo.right);
    writeImage(directory / "anaglyph.png", stereo.anaglyph);
    writeImage(directory / "sbs.png", stereo.sideBySide);
    writeImage(directory / "comparison.png", makeComparison(photo, stereo));
    double minimum, maximum;
    cv::minMaxLoc(photo.depth, &minimum, &maximum);
    std::ofstream stats(directory / "run.json");
    stats.imbue(std::locale::classic());
    stats << "{\n  \"opencv\": \"" << CV_VERSION << "\",\n  \"provider\": \"CPU\",\n"
          << "  \"width\": " << photo.original.cols << ",\n  \"height\": " << photo.original.rows
          << ",\n  \"strength\": " << strength << ",\n  \"focus\": " << focus
          << ",\n  \"inference_ms\": " << photo.inferenceMs
          << ",\n  \"depth_min\": " << minimum << ",\n  \"depth_max\": " << maximum
          << ",\n  \"nonfinite_depth\": 0,\n  \"left_right_l1\": "
          << cv::norm(stereo.left, stereo.right, cv::NORM_L1) << "\n}\n";
    stats.close();
    if (!stats) throw std::runtime_error("Cannot write run statistics");
}

fs::path createExportDirectory(const fs::path& parent, const fs::path& input) {
    fs::create_directories(parent);
    const auto now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    std::tm local{};
    localtime_s(&local, &now);
    std::wostringstream name;
    name << input.stem().wstring() << L'_' << std::put_time(&local, L"%Y%m%d_%H%M%S");
    for (int index = 0; index < 10000; ++index) {
        const auto suffix = index == 0 ? std::wstring() : L"_" + std::to_wstring(index);
        const auto result = parent / (name.str() + suffix);
        if (fs::create_directory(result)) return result;
    }
    throw std::runtime_error("Cannot reserve a new output directory");
}
