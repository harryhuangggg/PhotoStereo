#include "photo_window.hpp"
#include "depth_estimator.hpp"
#include <windows.h>
#include <commctrl.h>
#include <shobjidl.h>
#include <wrl/client.h>
#include <opencv2/imgproc.hpp>
#include <algorithm>
#include <cmath>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

using Microsoft::WRL::ComPtr;
namespace fs = std::filesystem;
namespace {
constexpr int openId = 101, saveId = 102, wiggleId = 103, resetId = 104;
constexpr int strengthId = 105, focusId = 106;

std::wstring wideMessage(const char* message) {
    const int count = MultiByteToWideChar(CP_UTF8, 0, message, -1, nullptr, 0);
    if (count <= 0) return L"操作失败，请检查图片、模型和输出目录。";
    std::vector<wchar_t> text(static_cast<size_t>(count));
    MultiByteToWideChar(CP_UTF8, 0, message, -1, text.data(), count);
    return std::wstring(text.data());
}

void checked(HRESULT result, const char* message) {
    if (FAILED(result)) throw std::runtime_error(message);
}

std::optional<fs::path> choosePath(HWND owner, bool folder, const fs::path& initial) {
    ComPtr<IFileOpenDialog> dialog;
    checked(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER,
                            IID_PPV_ARGS(dialog.GetAddressOf())), "Cannot create file dialog");
    FILEOPENDIALOGOPTIONS flags{};
    checked(dialog->GetOptions(&flags), "Cannot read file dialog options");
    flags |= FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST;
    flags |= folder ? FOS_PICKFOLDERS : FOS_FILEMUSTEXIST;
    checked(dialog->SetOptions(flags), "Cannot configure file dialog");
    dialog->SetTitle(folder ? L"选择保存位置（将在其中创建独立结果文件夹）" : L"打开需要转换的图片");
    if (!folder) {
        const COMDLG_FILTERSPEC filters[]{
            {L"图片文件", L"*.jpg;*.jpeg;*.png;*.bmp;*.tif;*.tiff;*.webp"},
            {L"所有文件", L"*.*"}
        };
        checked(dialog->SetFileTypes(2, filters), "Cannot set image file filters");
    }
    if (!initial.empty() && fs::is_directory(initial)) {
        ComPtr<IShellItem> item;
        if (SUCCEEDED(SHCreateItemFromParsingName(fs::absolute(initial).c_str(), nullptr,
                                                 IID_PPV_ARGS(item.GetAddressOf())))) dialog->SetFolder(item.Get());
    }
    const HRESULT result = dialog->Show(owner);
    if (result == HRESULT_FROM_WIN32(ERROR_CANCELLED)) return std::nullopt;
    checked(result, "File dialog failed");
    ComPtr<IShellItem> item;
    checked(dialog->GetResult(item.GetAddressOf()), "Cannot read selected item");
    PWSTR filename = nullptr;
    checked(item->GetDisplayName(SIGDN_FILESYSPATH, &filename), "Cannot read selected path");
    const fs::path selected(filename);
    CoTaskMemFree(filename);
    return selected;
}

class PhotoWindow {
public:
    PhotoWindow(PhotoDocument photo, DepthEstimator& estimator, const WindowOptions& options)
        : photo_(std::move(photo)), estimator_(estimator), options_(options),
          outputParent_(options.output), wiggle_(options.wiggle), dpi_(GetDpiForSystem()) {}

    ~PhotoWindow() { if (font_) DeleteObject(font_); }

    int run() {
        const HINSTANCE instance = GetModuleHandleW(nullptr);
        WNDCLASSW cls{};
        cls.lpfnWndProc = procedure;
        cls.hInstance = instance;
        cls.lpszClassName = L"PhotoStereoInteractiveWindow";
        cls.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        cls.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
        cls.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
        if (!RegisterClassW(&cls) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
            throw std::runtime_error("Cannot register photo window");
        }
        RECT work{};
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
        const int width = std::min(px(1180), static_cast<int>(work.right - work.left) - px(40));
        const int height = std::min(px(900), static_cast<int>(work.bottom - work.top) - px(50));
        HWND created = CreateWindowExW(0, cls.lpszClassName, L"PhotoStereo · 单张照片立体化",
            WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, CW_USEDEFAULT, CW_USEDEFAULT, width, height,
            nullptr, nullptr, instance, this);
        if (!created) throw std::runtime_error("Cannot create photo window");
        startedAt_ = GetTickCount64();
        wiggleStartedAt_ = startedAt_;
        if (!SetTimer(created, 1, 40, nullptr)) {
            DestroyWindow(created);
            throw std::runtime_error("Cannot start preview timer");
        }
        ShowWindow(created, SW_SHOW);
        UpdateWindow(created);
        MSG message{};
        int result;
        while ((result = static_cast<int>(GetMessageW(&message, nullptr, 0, 0))) > 0) {
            if (message.message == WM_KEYDOWN) {
                HWND button = nullptr;
                if (message.wParam == 'O') button = open_;
                else if (message.wParam == 'S') button = save_;
                else if (message.wParam == 'W') button = wiggleButton_;
                else if (message.wParam == 'R') button = reset_;
                if (button) { SendMessageW(button, BM_CLICK, 0, 0); continue; }
                if (message.wParam == VK_ESCAPE || message.wParam == 'Q') {
                    SendMessageW(created, WM_CLOSE, 0, 0); continue;
                }
            }
            if (!IsDialogMessageW(created, &message)) {
                TranslateMessage(&message);
                DispatchMessageW(&message);
            }
        }
        return result == -1 ? 1 : 0;
    }

private:
    int px(int value) const { return MulDiv(value, static_cast<int>(dpi_), 96); }

    HWND control(const wchar_t* className, const wchar_t* text, DWORD style, int id = 0) {
        HWND handle = CreateWindowExW(0, className, text, WS_CHILD | WS_VISIBLE | style,
            0, 0, 1, 1, window_, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
            GetModuleHandleW(nullptr), nullptr);
        if (!handle) throw std::runtime_error("Cannot create a window control");
        SendMessageW(handle, WM_SETFONT, reinterpret_cast<WPARAM>(font_), TRUE);
        return handle;
    }

    void initialize() {
        font_ = CreateFontW(-px(16), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
            DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei UI");
        if (!font_) throw std::runtime_error("Cannot create interface font");
        open_ = control(L"BUTTON", L"打开图片 (O)", WS_TABSTOP | BS_PUSHBUTTON, openId);
        save_ = control(L"BUTTON", L"保存结果 (S)", WS_TABSTOP | BS_PUSHBUTTON, saveId);
        wiggleButton_ = control(L"BUTTON", L"开始摆动 (W)", WS_TABSTOP | BS_AUTOCHECKBOX | BS_PUSHLIKE, wiggleId);
        reset_ = control(L"BUTTON", L"重置参数 (R)", WS_TABSTOP | BS_PUSHBUTTON, resetId);
        path_ = control(L"STATIC", L"", SS_LEFT | SS_ENDELLIPSIS);
        strengthLabel_ = control(L"STATIC", L"", SS_LEFT);
        strength_ = control(TRACKBAR_CLASSW, L"立体强度", WS_TABSTOP | TBS_HORZ | TBS_AUTOTICKS, strengthId);
        focusLabel_ = control(L"STATIC", L"", SS_LEFT);
        focus_ = control(TRACKBAR_CLASSW, L"焦平面", WS_TABSTOP | TBS_HORZ | TBS_AUTOTICKS, focusId);
        status_ = control(L"STATIC", L"", SS_LEFT | SS_ENDELLIPSIS);
        SendMessageW(strength_, TBM_SETRANGE, TRUE, MAKELPARAM(0, std::min(128, photo_.original.cols)));
        SendMessageW(strength_, TBM_SETPOS, TRUE, static_cast<LPARAM>(std::lround(options_.strength)));
        SendMessageW(strength_, TBM_SETTICFREQ, 16, 0);
        SendMessageW(focus_, TBM_SETRANGE, TRUE, MAKELPARAM(0, 100));
        SendMessageW(focus_, TBM_SETPOS, TRUE, static_cast<LPARAM>(std::lround(options_.focus * 100)));
        SendMessageW(focus_, TBM_SETTICFREQ, 10, 0);
        SendMessageW(wiggleButton_, BM_SETCHECK, wiggle_ ? BST_CHECKED : BST_UNCHECKED, 0);
        layout();
        updateLabels();
        rebuild();
    }

    void layout() {
        if (!strength_) return;
        RECT area{};
        GetClientRect(window_, &area);
        const int half = area.right / 2;
        MoveWindow(open_, px(16), px(12), px(120), px(32), TRUE);
        MoveWindow(save_, px(148), px(12), px(120), px(32), TRUE);
        MoveWindow(wiggleButton_, px(280), px(12), px(150), px(32), TRUE);
        MoveWindow(reset_, px(442), px(12), px(120), px(32), TRUE);
        MoveWindow(path_, px(16), px(54), area.right - px(32), px(24), TRUE);
        MoveWindow(strengthLabel_, px(16), px(90), px(130), px(25), TRUE);
        MoveWindow(strength_, px(146), px(83), half - px(170), px(36), TRUE);
        MoveWindow(focusLabel_, half, px(90), px(130), px(25), TRUE);
        MoveWindow(focus_, half + px(130), px(83), half - px(146), px(36), TRUE);
        MoveWindow(status_, px(16), area.bottom - px(29), area.right - px(32), px(24), TRUE);
        imageRect_ = {px(16), px(128), area.right - px(16), area.bottom - px(40)};
        InvalidateRect(window_, nullptr, FALSE);
    }

    float strengthValue() const { return static_cast<float>(SendMessageW(strength_, TBM_GETPOS, 0, 0)); }
    float focusValue() const { return static_cast<float>(SendMessageW(focus_, TBM_GETPOS, 0, 0)) / 100.0f; }

    void updateLabels() {
        SetWindowTextW(strengthLabel_, (L"立体强度：" + std::to_wstring(static_cast<int>(strengthValue())) + L" px").c_str());
        wchar_t label[80]{};
        swprintf_s(label, L"焦平面：%.2f", focusValue());
        SetWindowTextW(focusLabel_, label);
        SetWindowTextW(path_, (L"当前图片：" + photo_.input.wstring()).c_str());
        SetWindowTextW(wiggleButton_, wiggle_ ? L"停止摆动 (W)" : L"开始摆动 (W)");
    }

    void status(const std::wstring& text) { SetWindowTextW(status_, text.c_str()); }

    std::optional<fs::path> choose(bool folder, const fs::path& initial) {
        choosing_ = true;
        try {
            auto result = choosePath(window_, folder, initial);
            choosing_ = false;
            return result;
        } catch (...) { choosing_ = false; throw; }
    }

    void rebuild() {
        stereo_ = makeStereo(photo_.original, photo_.nearDepth, strengthValue(), focusValue());
        cv::cvtColor(makeComparison(photo_, stereo_), comparison_, cv::COLOR_BGR2BGRA);
        wiggleFrames_.clear();
        if (wiggle_) {
            // Cache views once; the timer displays them without model inference.
            for (int index = 0; index < 9; ++index) {
                cv::Mat bgra;
                cv::cvtColor(renderView(photo_.original, photo_.nearDepth, strengthValue(),
                             focusValue(), -1.0f + index * 0.25f), bgra, cv::COLOR_BGR2BGRA);
                wiggleFrames_.push_back(std::move(bgra));
            }
            frame_ = wiggleFrames_[4];
        } else frame_ = comparison_;
        dirty_ = false;
        lastFrame_ = -1;
        updateLabels();
        status(wiggle_ ? L"摆动预览：无需眼镜观察前后层次；保存按钮导出静态立体图片。"
                       : L"焦平面 0 = 远处，1 = 近处；红青图使用左红右青眼镜。按 S 保存，Q 退出。");
        InvalidateRect(window_, &imageRect_, FALSE);
    }

    void openPhoto() {
        const auto selected = choose(false, fs::absolute(photo_.input).parent_path());
        if (!selected) { status(L"已取消选图，当前图片保持不变。"); return; }
        status(L"正在估计新图片的深度，请稍候……");
        UpdateWindow(window_);
        const HCURSOR oldCursor = SetCursor(LoadCursorW(nullptr, IDC_WAIT));
        try {
            auto next = loadPhoto(estimator_, *selected);
            photo_ = std::move(next);
            SendMessageW(strength_, TBM_SETRANGEMAX, TRUE, std::min(128, photo_.original.cols));
            rebuild();
            SetCursor(oldCursor);
        } catch (...) { SetCursor(oldCursor); throw; }
    }

    void save() {
        const auto parent = choose(true,
            fs::is_directory(outputParent_) ? outputParent_ : outputParent_.parent_path());
        if (!parent) { status(L"已取消保存，没有写入新的结果。"); return; }
        if (dirty_) rebuild();
        status(L"正在保存图片与参数……");
        UpdateWindow(window_);
        const auto target = createExportDirectory(*parent, photo_.input);
        savePhoto(photo_, stereo_, target, strengthValue(), focusValue());
        outputParent_ = *parent;
        status(L"已保存：" + target.wstring());
    }

    void onTimer() {
        // A modal dialog owns a nested message loop; never destroy its owner there.
        if (choosing_) return;
        const auto now = GetTickCount64();
        if (options_.previewMs > 0 && now - startedAt_ >= static_cast<ULONGLONG>(options_.previewMs)) {
            DestroyWindow(window_); return;
        }
        if (dirty_ && now - changedAt_ >= 120) rebuild();
        if (wiggle_ && !dirty_ && !wiggleFrames_.empty()) {
            const double seconds = (now - wiggleStartedAt_) / 1000.0;
            const int index = std::clamp(static_cast<int>(std::lround(
                (std::sin(seconds * 3.141592653589793) + 1.0) * 4.0)), 0, 8);
            if (index != lastFrame_) {
                frame_ = wiggleFrames_[static_cast<size_t>(index)];
                lastFrame_ = index;
                InvalidateRect(window_, &imageRect_, FALSE);
            }
        }
    }

    void paint() {
        PAINTSTRUCT paint{};
        const HDC dc = BeginPaint(window_, &paint);
        RECT client{};
        GetClientRect(window_, &client);
        FillRect(dc, &client, GetSysColorBrush(COLOR_WINDOW));
        SetDCBrushColor(dc, RGB(25, 28, 33));
        FillRect(dc, &imageRect_, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
        if (!frame_.empty()) {
            const double scale = std::min((imageRect_.right - imageRect_.left) / static_cast<double>(frame_.cols),
                                          (imageRect_.bottom - imageRect_.top) / static_cast<double>(frame_.rows));
            const int width = std::max(1, static_cast<int>(frame_.cols * scale));
            const int height = std::max(1, static_cast<int>(frame_.rows * scale));
            const int x = imageRect_.left + (imageRect_.right - imageRect_.left - width) / 2;
            const int y = imageRect_.top + (imageRect_.bottom - imageRect_.top - height) / 2;
            BITMAPINFO info{};
            info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
            info.bmiHeader.biWidth = frame_.cols;
            info.bmiHeader.biHeight = -frame_.rows;
            info.bmiHeader.biPlanes = 1;
            info.bmiHeader.biBitCount = 32;
            info.bmiHeader.biCompression = BI_RGB;
            SetStretchBltMode(dc, HALFTONE);
            SetBrushOrgEx(dc, 0, 0, nullptr);
            StretchDIBits(dc, x, y, width, height, 0, 0, frame_.cols, frame_.rows,
                          frame_.data, &info, DIB_RGB_COLORS, SRCCOPY);
        }
        EndPaint(window_, &paint);
    }

    LRESULT handle(UINT message, WPARAM wParam, LPARAM lParam) {
        switch (message) {
        case WM_CREATE: initialize(); return 0;
        case WM_SIZE: layout(); return 0;
        case WM_GETMINMAXINFO: {
            auto* info = reinterpret_cast<MINMAXINFO*>(lParam);
            info->ptMinTrackSize = {px(820), px(560)}; return 0;
        }
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: paint(); return 0;
        case WM_HSCROLL:
            if (reinterpret_cast<HWND>(lParam) == strength_ || reinterpret_cast<HWND>(lParam) == focus_) {
                updateLabels(); dirty_ = true; changedAt_ = GetTickCount64();
            }
            return 0;
        case WM_COMMAND:
            if (HIWORD(wParam) != BN_CLICKED) break;
            switch (LOWORD(wParam)) {
            case openId: openPhoto(); break;
            case saveId: save(); break;
            case wiggleId:
                wiggle_ = SendMessageW(wiggleButton_, BM_GETCHECK, 0, 0) == BST_CHECKED;
                wiggleStartedAt_ = GetTickCount64(); rebuild(); break;
            case resetId:
                SendMessageW(strength_, TBM_SETPOS, TRUE, std::min(24, photo_.original.cols));
                SendMessageW(focus_, TBM_SETPOS, TRUE, 50);
                wiggle_ = false;
                SendMessageW(wiggleButton_, BM_SETCHECK, BST_UNCHECKED, 0);
                rebuild(); break;
            }
            return 0;
        case WM_TIMER: onTimer(); return 0;
        case WM_CLOSE: DestroyWindow(window_); return 0;
        case WM_DESTROY: KillTimer(window_, 1); PostQuitMessage(0); return 0;
        }
        return DefWindowProcW(window_, message, wParam, lParam);
    }

    static LRESULT CALLBACK procedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
        auto* self = reinterpret_cast<PhotoWindow*>(GetWindowLongPtrW(window, GWLP_USERDATA));
        if (message == WM_NCCREATE) {
            self = static_cast<PhotoWindow*>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
            self->window_ = window;
            SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        }
        if (!self) return DefWindowProcW(window, message, wParam, lParam);
        try { return self->handle(message, wParam, lParam); }
        catch (const std::exception& error) {
            self->dirty_ = false;
            self->status(L"操作失败，请检查所选图片和保存目录。");
            MessageBoxW(window, wideMessage(error.what()).c_str(), L"PhotoStereo · 操作失败", MB_OK | MB_ICONERROR);
            return message == WM_CREATE ? -1 : 0;
        }
    }

    PhotoDocument photo_;
    DepthEstimator& estimator_;
    WindowOptions options_;
    fs::path outputParent_;
    StereoImages stereo_;
    cv::Mat comparison_, frame_;
    std::vector<cv::Mat> wiggleFrames_;
    HWND window_ = nullptr;
    HWND open_ = nullptr, save_ = nullptr, wiggleButton_ = nullptr, reset_ = nullptr;
    HWND path_ = nullptr, strengthLabel_ = nullptr, focusLabel_ = nullptr;
    HWND strength_ = nullptr, focus_ = nullptr, status_ = nullptr;
    RECT imageRect_{};
    bool wiggle_ = false, dirty_ = false, choosing_ = false;
    HFONT font_ = nullptr;
    UINT dpi_ = 96;
    int lastFrame_ = -1;
    ULONGLONG startedAt_ = 0, changedAt_ = 0, wiggleStartedAt_ = 0;
};
}

int runPhotoWindow(PhotoDocument photo, DepthEstimator& estimator, const WindowOptions& options) {
    SetProcessDPIAware();
    INITCOMMONCONTROLSEX controls{sizeof(INITCOMMONCONTROLSEX), ICC_BAR_CLASSES};
    if (!InitCommonControlsEx(&controls)) throw std::runtime_error("Cannot initialize window controls");
    const HRESULT initialized = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    checked(initialized, "Cannot initialize Windows file dialogs");
    try {
        const int result = PhotoWindow(std::move(photo), estimator, options).run();
        CoUninitialize(); return result;
    } catch (...) { CoUninitialize(); throw; }
}
