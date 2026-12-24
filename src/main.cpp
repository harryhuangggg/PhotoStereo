#include "depth_estimator.hpp"
#include "photo_document.hpp"
#include "photo_window.hpp"
#include <windows.h>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>
#include <utility>

namespace fs = std::filesystem;
namespace {
fs::path resourceRoot() {
    if (fs::is_regular_file("models/depth_anything_v2_small.onnx")) return fs::current_path();
    wchar_t executable[32768]{};
    const DWORD length = GetModuleFileNameW(nullptr, executable, 32768);
    if (!length || length == 32768) throw std::runtime_error("Cannot resolve executable path");
    fs::path root = fs::path(executable).parent_path();
    for (int level = 0; level < 4; ++level) {
        if (fs::is_regular_file(root / "models/depth_anything_v2_small.onnx")) return root;
        root = root.parent_path();
    }
    return fs::current_path();
}

struct Options {
    fs::path input, model;
    WindowOptions window;
    bool gui = true;
};

float number(const std::wstring& value) {
    size_t used = 0;
    const float result = std::stof(value, &used);
    if (used != value.size() || !std::isfinite(result)) throw std::invalid_argument("Invalid numeric argument");
    return result;
}

Options parse(int argc, wchar_t* argv[]) {
    const auto root = resourceRoot();
    Options options;
    options.input = root / "samples/aloe.jpg";
    options.model = root / "models/depth_anything_v2_small.onnx";
    options.window.output = root / "outputs/demo";
    for (int index = 1; index < argc; ++index) {
        const std::wstring arg = argv[index];
        if (arg == L"--no-gui") { options.gui = false; continue; }
        if (arg == L"--wiggle") { options.window.wiggle = true; continue; }
        if (index + 1 >= argc) throw std::invalid_argument("Option is missing a value");
        const std::wstring value = argv[++index];
        if (arg == L"--input") options.input = value;
        else if (arg == L"--model") options.model = value;
        else if (arg == L"--output") options.window.output = value;
        else if (arg == L"--strength") options.window.strength = number(value);
        else if (arg == L"--focus") options.window.focus = number(value);
        else if (arg == L"--preview-ms") {
            const float milliseconds = number(value);
            if (milliseconds < 1 || milliseconds > 60000 || std::floor(milliseconds) != milliseconds) {
                throw std::invalid_argument("preview-ms must be an integer in [1,60000]");
            }
            options.window.previewMs = static_cast<int>(milliseconds);
        } else throw std::invalid_argument("Unknown option");
    }
    if (options.window.strength < 0 || options.window.strength > 128) {
        throw std::invalid_argument("strength must be in [0,128]");
    }
    if (options.window.focus < 0 || options.window.focus > 1) {
        throw std::invalid_argument("focus must be in [0,1]");
    }
    if (!options.gui && options.window.wiggle) {
        throw std::invalid_argument("--wiggle is a GUI preview option; remove --no-gui");
    }
    return options;
}
}

int wmain(int argc, wchar_t* argv[]) {
    try {
        if (argc == 2 && std::wstring(argv[1]) == L"--help") {
            std::cout << "PhotoStereo (C++17 / OpenCV / ONNX Runtime CPU)\n"
                      << "photo_stereo --input photo.jpg --model model.onnx --output outputs/demo\n"
                      << "             [--strength 24] [--focus 0.5] [--no-gui | --wiggle]\n"
                      << "GUI: Open (O), Save (S), Wiggle (W), Reset (R), strength/focus sliders, Q/Esc exits.\n"
                      << "Default resources are found relative to the working directory or the executable.\n"
                      << "--preview-ms N closes the GUI automatically after N milliseconds.\n";
            return 0;
        }
        const auto options = parse(argc, argv);
        DepthEstimator estimator(options.model);
        auto photo = loadPhoto(estimator, options.input);
        if (options.window.strength > photo.original.cols) {
            throw std::invalid_argument("Image is too small for the selected strength");
        }
        std::cout << "OpenCV " << CV_VERSION << "; ONNX Runtime CPU; input "
                  << estimator.inputWidth() << 'x' << estimator.inputHeight()
                  << "; inference: " << photo.inferenceMs << " ms\n";
        if (options.gui) return runPhotoWindow(std::move(photo), estimator, options.window);
        const auto stereo = makeStereo(photo.original, photo.nearDepth, options.window.strength, options.window.focus);
        savePhoto(photo, stereo, options.window.output, options.window.strength, options.window.focus);
        std::cout << "Saved 8 PNGs and run.json; focus: " << options.window.focus << '\n';
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Error: " << error.what() << '\n';
        return 1;
    }
}
