cmake_minimum_required(VERSION 3.25)
project(PhotoStereo LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
find_package(OpenCV REQUIRED COMPONENTS core imgproc imgcodecs highgui photo)

add_library(stereo_core src/stereo.cpp)
target_include_directories(stereo_core PUBLIC src ${OpenCV_INCLUDE_DIRS})
target_link_libraries(stereo_core PUBLIC ${OpenCV_LIBS})
if(MSVC)
    target_compile_options(stereo_core PUBLIC /utf-8 /W4)
    target_compile_definitions(stereo_core PUBLIC NOMINMAX WIN32_LEAN_AND_MEAN)
endif()

include(CTest)
if(BUILD_TESTING)
    add_executable(stereo_tests tests/stereo_tests.cpp)
    target_link_libraries(stereo_tests PRIVATE stereo_core)
    add_test(NAME stereo_core COMMAND stereo_tests)
endif()

# Copy the matching OpenCV DLL next to all executables (works from VS F5 too).
add_custom_command(TARGET stereo_core POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "$<TARGET_FILE:opencv_world>" "$<TARGET_FILE_DIR:stereo_core>")

option(BUILD_DEPTH_APP "Build the real-model photo converter" ON)
set(ONNXRUNTIME_ROOT "${CMAKE_SOURCE_DIR}/_deps/onnxruntime" CACHE PATH "ONNX Runtime C++ SDK")
if(BUILD_DEPTH_APP)
    find_path(ORT_INCLUDE onnxruntime_cxx_api.h PATHS "${ONNXRUNTIME_ROOT}/include" NO_DEFAULT_PATH REQUIRED)
    find_library(ORT_LIBRARY onnxruntime PATHS "${ONNXRUNTIME_ROOT}/lib" NO_DEFAULT_PATH REQUIRED)
    add_executable(photo_stereo src/main.cpp src/depth_estimator.cpp src/photo_document.cpp src/photo_window.cpp)
    target_compile_definitions(photo_stereo PRIVATE UNICODE _UNICODE)
    target_include_directories(photo_stereo SYSTEM PRIVATE "${ORT_INCLUDE}")
    target_link_libraries(photo_stereo PRIVATE stereo_core "${ORT_LIBRARY}" comctl32 ole32 shell32 uuid gdi32 user32)
    add_custom_command(TARGET photo_stereo POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${ONNXRUNTIME_ROOT}/lib/onnxruntime.dll" "$<TARGET_FILE_DIR:photo_stereo>")
    set_property(DIRECTORY PROPERTY VS_STARTUP_PROJECT photo_stereo)
    set_target_properties(photo_stereo PROPERTIES
        VS_DEBUGGER_WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
        VS_DEBUGGER_COMMAND_ARGUMENTS "--input samples/aloe.jpg --output outputs/demo")
endif()
