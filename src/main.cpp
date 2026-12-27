#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#define _WIN32_WINNT 0x0601

#include <windows.h>
#include <commctrl.h>
#include <pdh.h>
#include <pdhmsg.h>
#include <shellapi.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <cwchar>
#include <cstring>
#include <string>
#include <vector>

#ifndef MOD_NOREPEAT
#define MOD_NOREPEAT 0x4000
#endif

#ifndef IDI_APP_ICON
#define IDI_APP_ICON 101
#endif

namespace {

const wchar_t* kMainClass = L"SystemMonitorWidgetClass";
const wchar_t* kHoverClass = L"SystemMonitorWidgetHoverClass";
const wchar_t* kAuthClass = L"SystemMonitorWidgetAuthClass";
const wchar_t* kAppearanceClass = L"SystemMonitorWidgetAppearanceClass";
const wchar_t* kSingleMutex = L"Local\\SystemMonitorWidgetSingleton";
const wchar_t* kSettingsKey = L"Software\\SystemMonitorWidget";
const wchar_t* kRunKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
const wchar_t* kRunValue = L"SystemMonitorWidget";
const wchar_t* kSensorTaskName = L"SystemMonitorWidgetSensor";
const wchar_t* kSensorMapName = L"Local\\SystemMonitorWidgetSensor";
const wchar_t* kSensorStopEvent = L"Local\\SystemMonitorWidgetSensorStop";
const uint32_t kSensorMagic = 0x534D4F4EU;
const uint32_t kSensorVersion = 1;

const UINT kTrayMessage = WM_APP + 1;
const UINT kShowFromSecondInstance = WM_APP + 2;
const UINT kQueryTrayState = WM_APP + 3;
const UINT kQueryTrayError = WM_APP + 4;
const UINT kHideFromCommand = WM_APP + 6;
const UINT kToggleFromCommand = WM_APP + 7;
const UINT kAuthFromCommand = WM_APP + 8;
const UINT kAppearanceFromCommand = WM_APP + 9;
const UINT kTokenPeriodFromCommand = WM_APP + 10;
const UINT_PTR kSampleTimer = 1;
const int kHotkeyId = 1;

const int kMetricCount = 7;
const int kBaseWidth = 728;
const int kBaseHoverWidth = 480;
const int kBaseHeight = 72;
const int kBaseHoverHeight = 238;
const int kBaseAuthWidth = 560;
const int kBaseAuthHeight = 380;
const int kHistorySamples = 60;
const int kHotkeyModifiers = MOD_CONTROL | MOD_ALT | MOD_NOREPEAT;
const UINT kHotkeyVk = 'M';
const int kBaseAppearanceWidth = 520;
const int kBaseAppearanceHeight = 390;
const int kDefaultOpacity = 100;
const int kDefaultSizePercent = 100;
const int kMinOpacity = 40;
const int kMaxOpacity = 100;
const int kMinSizePercent = 70;
const int kMaxSizePercent = 150;
const COLORREF kDefaultBgColor = RGB(15, 23, 42);

enum MenuCommand {
  kMenuToggle = 1001,
  kMenuTopmost = 1002,
  kMenuAutoStart = 1003,
  kMenuExit = 1004,
  kMenuAuth = 1005,
  kMenuAppearance = 1006,
  kMenuTokenDay = 1010,
  kMenuTokenMonth = 1011,
  kMenuTokenYear = 1012,
};

enum TokenPeriod {
  kTokenDay = 0,
  kTokenMonth = 1,
  kTokenYear = 2,
};

enum MetricId {
  kCpuTemp = 0,
  kCpuUse = 1,
  kMemUse = 2,
  kGpuTemp = 3,
  kGpuUse = 4,
  kTokenSpeed = 5,
  kBalance = 6,
};

enum AuthMode {
  kAuthNone = 0,
  kAuthTemporary = 1,
  kAuthPermanent = 2,
  kAuthDenied = 3,
};

const int kAuthButtonTemporary = 2001;
const int kAuthButtonPermanent = 2002;
const int kAuthButtonDeny = 2003;

const wchar_t* kMetricLabels[] = {
    L"CPU 温度",
    L"CPU 占用",
    L"内存占用",
    L"显卡温度",
    L"显卡占用",
    L"Token/s",
    L"余额",
};

const COLORREF kColorBg = RGB(15, 23, 42);
const COLORREF kColorHoverBg = RGB(10, 17, 32);
const COLORREF kColorBorder = RGB(51, 65, 85);
const COLORREF kColorDivider = RGB(30, 41, 59);
const COLORREF kColorTrack = RGB(30, 41, 59);
const COLORREF kColorLabel = RGB(148, 163, 184);
const COLORREF kColorText = RGB(226, 232, 240);
const COLORREF kColorMuted = RGB(100, 116, 139);
const COLORREF kColorGray = RGB(100, 116, 139);
const COLORREF kGradientGreen = RGB(34, 197, 94);
const COLORREF kGradientAmber = RGB(234, 179, 8);
const COLORREF kGradientDarkRed = RGB(127, 29, 29);
const COLORREF kDshGold = RGB(251, 191, 36);
const COLORREF kDshCyan = RGB(34, 211, 238);
const COLORREF kBgPalette[] = {
    RGB(15, 23, 42),  // 深蓝
    RGB(9, 9, 11),    // 午夜黑
    RGB(31, 41, 55),  // 石墨灰
    RGB(5, 46, 43),   // 墨绿
    RGB(36, 27, 58),  // 暗紫
    RGB(23, 37, 84),  // 藏青
    RGB(59, 18, 32),  // 酒红
    RGB(59, 42, 32),  // 深棕
};
const int kBgPaletteCount = static_cast<int>(sizeof(kBgPalette) / sizeof(kBgPalette[0]));

struct TokenUsageBucket {
  std::wstring label;
  unsigned long long tokens = 0;
};

struct DshMetrics {
  bool available = false;
  double throughput = -1.0;
  std::wstring balanceState = L"unavailable";
  std::wstring balanceMain;
  std::wstring balanceBonus;
  uint64_t balanceUpdated = 0;
  std::wstring historyState = L"loading";
  std::vector<TokenUsageBucket> dayUsage;
  std::vector<TokenUsageBucket> monthUsage;
  std::vector<TokenUsageBucket> yearUsage;
};

struct SensorSharedMemory {
  uint32_t magic;
  uint32_t status;
  uint64_t timeMs;
  double tempC;
  uint32_t version;
  uint32_t reserved;
};

struct Metrics {
  double cpuUsage = -1.0;
  double cpuTemp = -1.0;
  unsigned long long memTotal = 0;
  unsigned long long memAvail = 0;
  double memUsage = -1.0;
  bool gpuAvailable = false;
  double gpuUsage = -1.0;
  double gpuTemp = -1.0;
  unsigned long long gpuMemTotal = 0;
  unsigned long long gpuMemUsed = 0;
  double gpuPower = -1.0;
  unsigned int gpuFan = 0;
  bool gpuFanAvailable = false;
  std::wstring gpuName;
  bool cpuTempAuthorized = false;
};

struct Buffer {
  HDC dc = nullptr;
  HBITMAP bitmap = nullptr;
  HGDIOBJ oldBitmap = nullptr;
  int width = 0;
  int height = 0;
};

struct AppState {
  HINSTANCE instance = nullptr;
  HWND window = nullptr;
  HWND hover = nullptr;
  HICON icon = nullptr;
  HFONT labelFont = nullptr;
  HFONT valueFont = nullptr;
  HFONT titleFont = nullptr;
  HFONT bodyFont = nullptr;
  HFONT smallFont = nullptr;
  HFONT authTitleFont = nullptr;
  HFONT authButtonFont = nullptr;
  HFONT fixedTitleFont = nullptr;
  HFONT fixedBodyFont = nullptr;
  HFONT fixedSmallFont = nullptr;
  HFONT fixedValueFont = nullptr;
  HFONT fixedButtonFont = nullptr;
  int dpi = 96;
  bool topmost = true;
  bool autoStart = false;
  bool hasSavedPosition = false;
  int savedX = 0;
  int savedY = 0;
  bool hoverVisible = false;
  bool trayAdded = false;
  DWORD trayError = 0;
  int authMode = kAuthNone;
  double lastGoodCpuTemp = -1.0;
  uint64_t lastGoodCpuTempAt = 0;
  uint64_t lastSensorRestartAttempt = 0;
  bool forceAuthPrompt = false;
  bool authPromptActive = false;
  HWND authDialog = nullptr;
  int authDialogResult = 0;
  int authHover = -1;
  RECT authButtons[3] = {};
  Buffer authBack;
  int opacityPercent = kDefaultOpacity;
  int sizePercent = kDefaultSizePercent;
  COLORREF bgColor = kDefaultBgColor;
  int tokenPeriod = kTokenDay;
  bool appearancePromptActive = false;
  HWND appearanceDialog = nullptr;
  int appearanceHover = -1;
  int appearanceDrag = -1;
  RECT appearanceOpacityTrack = {};
  RECT appearanceSizeTrack = {};
  RECT appearanceSwatches[kBgPaletteCount] = {};
  RECT appearanceCloseButton = {};
  RECT appearanceResetButton = {};
  RECT appearanceDoneButton = {};
  Buffer appearanceBack;
  int hoverMetric = kCpuUse;
  int mainWidth = 0;
  double history[kMetricCount][kHistorySamples] = {};
  int historyCount = 0;
  int threads = 1;
  int cores = 1;
  std::wstring cpuName;
  Metrics metrics;
  DshMetrics dsh;
  Buffer mainBack;
  Buffer hoverBack;
};

AppState g;
UINT g_taskbarCreatedMessage = 0;
void CreateFonts();

int U(int value) {
  return MulDiv(value, g.dpi, 96);
}

int S(int value) {
  const int scaledDpi = MulDiv(g.dpi, g.sizePercent, 100);
  return MulDiv(value, scaledDpi, 96);
}

std::wstring FormatPct(double value) {
  if (!std::isfinite(value) || value < 0.0) return L"--";
  int rounded = static_cast<int>(std::lround(value));
  if (rounded < 0) rounded = 0;
  if (rounded > 100) rounded = 100;
  return std::to_wstring(rounded) + L"%";
}

std::wstring FormatTemp(double value) {
  if (!std::isfinite(value) || value < 0.0) return L"--";
  return std::to_wstring(static_cast<int>(std::lround(value))) + L"°C";
}

std::wstring FormatTokenSpeed(double value, bool withUnit = false) {
  if (!std::isfinite(value) || value < 0.0) return L"--";
  wchar_t buffer[48] = {};
  std::swprintf(buffer, 48, value >= 100.0 ? L"%.0f" : L"%.1f", value);
  std::wstring text(buffer);
  if (withUnit) text += L" tok/s";
  return text;
}

std::wstring FormatTokenAmount(double value) {
  if (!std::isfinite(value) || value < 0.0) return L"--";
  wchar_t buffer[64] = {};
  if (value >= 100000000.0) {
    const double yi = value / 100000000.0;
    std::swprintf(buffer, 64, yi >= 100.0 ? L"%.0f亿" : yi >= 10.0 ? L"%.1f亿" : L"%.2f亿", yi);
  } else if (value >= 10000.0) {
    const double wan = value / 10000.0;
    std::swprintf(buffer, 64, wan >= 100.0 ? L"%.0f万" : wan >= 10.0 ? L"%.1f万" : L"%.2f万", wan);
  } else {
    std::swprintf(buffer, 64, L"%.0f", value);
  }
  return buffer;
}

std::wstring Utf8OrAcpToWide(const char* text) {
  if (text == nullptr || text[0] == '\0') return L"";
  int length = MultiByteToWideChar(CP_UTF8, 0, text, -1, nullptr, 0);
  UINT codepage = CP_UTF8;
  if (length <= 0) {
    codepage = CP_ACP;
    length = MultiByteToWideChar(codepage, 0, text, -1, nullptr, 0);
  }
  if (length <= 0) return L"";
  std::wstring result(static_cast<size_t>(length), L'\0');
  MultiByteToWideChar(codepage, 0, text, -1, &result[0], length);
  if (!result.empty() && result.back() == L'\0') result.pop_back();
  return result;
}

std::wstring TrimRight(std::wstring text) {
  while (!text.empty()) {
    wchar_t c = text.back();
    if (c != L' ' && c != L'\t' && c != L'\r' && c != L'\n') break;
    text.pop_back();
  }
  return text;
}

void FillRectSolid(HDC dc, int left, int top, int right, int bottom, COLORREF color) {
  RECT rect = {left, top, right, bottom};
  HBRUSH brush = CreateSolidBrush(color);
  FillRect(dc, &rect, brush);
  DeleteObject(brush);
}

void ReleaseBuffer(Buffer& buffer) {
  if (buffer.dc != nullptr) {
    if (buffer.oldBitmap != nullptr) SelectObject(buffer.dc, buffer.oldBitmap);
    if (buffer.bitmap != nullptr) DeleteObject(buffer.bitmap);
    DeleteDC(buffer.dc);
  }
  buffer.dc = nullptr;
  buffer.bitmap = nullptr;
  buffer.oldBitmap = nullptr;
  buffer.width = 0;
  buffer.height = 0;
}

bool EnsureBuffer(Buffer& buffer, HWND window, int width, int height) {
  if (width <= 0 || height <= 0) return false;
  if (buffer.dc != nullptr && buffer.width == width && buffer.height == height) return true;
  ReleaseBuffer(buffer);
  HDC windowDc = GetDC(window);
  if (windowDc == nullptr) return false;
  buffer.dc = CreateCompatibleDC(windowDc);
  buffer.bitmap = CreateCompatibleBitmap(windowDc, width, height);
  ReleaseDC(window, windowDc);
  if (buffer.dc == nullptr || buffer.bitmap == nullptr) {
    ReleaseBuffer(buffer);
    return false;
  }
  buffer.oldBitmap = SelectObject(buffer.dc, buffer.bitmap);
  buffer.width = width;
  buffer.height = height;
  return true;
}

void DrawTextBlock(HDC dc, const std::wstring& text, int x, int y, int width, int height, HFONT font,
                   COLORREF color, UINT flags) {
  HGDIOBJ oldFont = SelectObject(dc, font);
  SetTextColor(dc, color);
  SetBkMode(dc, TRANSPARENT);
  RECT rect = {x, y, x + width, y + height};
  DrawTextW(dc, text.c_str(), static_cast<int>(text.size()), &rect, flags | DT_NOPREFIX);
  SelectObject(dc, oldFont);
}

HFONT CreateWidgetFont(int pointSize, int weight, const wchar_t* face) {
  const int scaledDpi = MulDiv(g.dpi, g.sizePercent, 100);
  return CreateFontW(-MulDiv(pointSize, scaledDpi, 72), 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                     OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, face);
}

HFONT CreateFixedUIFont(int pointSize, int weight, const wchar_t* face) {
  return CreateFontW(-MulDiv(pointSize, g.dpi, 72), 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                     OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, face);
}

// ---- CPU usage -----------------------------------------------------------

class CpuUsageSampler {
 public:
  void Prime() {
    FILETIME idle = {};
    FILETIME kernel = {};
    FILETIME user = {};
    if (GetSystemTimes(&idle, &kernel, &user)) {
      idle_ = ToU64(idle);
      kernel_ = ToU64(kernel);
      user_ = ToU64(user);
      have_ = true;
    } else {
      have_ = false;
    }
  }

  double Sample() {
    FILETIME idle = {};
    FILETIME kernel = {};
    FILETIME user = {};
    if (!GetSystemTimes(&idle, &kernel, &user)) return -1.0;
    const unsigned long long nextIdle = ToU64(idle);
    const unsigned long long nextKernel = ToU64(kernel);
    const unsigned long long nextUser = ToU64(user);
    double result = -1.0;
    if (have_) {
      const unsigned long long idleDelta = nextIdle >= idle_ ? nextIdle - idle_ : 0;
      const unsigned long long kernelDelta = nextKernel >= kernel_ ? nextKernel - kernel_ : 0;
      const unsigned long long userDelta = nextUser >= user_ ? nextUser - user_ : 0;
      const unsigned long long total = kernelDelta + userDelta;
      if (total > 0) {
        const double busy = static_cast<double>(total - std::min(total, idleDelta));
        result = busy * 100.0 / static_cast<double>(total);
        if (result < 0.0) result = 0.0;
        if (result > 100.0) result = 100.0;
      }
    }
    idle_ = nextIdle;
    kernel_ = nextKernel;
    user_ = nextUser;
    have_ = true;
    return result;
  }

 private:
  static unsigned long long ToU64(const FILETIME& value) {
    ULARGE_INTEGER integer = {};
    integer.LowPart = value.dwLowDateTime;
    integer.HighPart = value.dwHighDateTime;
    return integer.QuadPart;
  }

  bool have_ = false;
  unsigned long long idle_ = 0;
  unsigned long long kernel_ = 0;
  unsigned long long user_ = 0;
};

// ---- CPU temperature (Windows ACPI thermal-zone performance counter) ------

class CpuTemperatureSampler {
 public:
  ~CpuTemperatureSampler() { Close(); }

  bool Init() {
    Close();
    PDH_STATUS status = PdhOpenQueryW(nullptr, 0, &query_);
    if (status != ERROR_SUCCESS) return false;
    status = PdhAddEnglishCounterW(query_, L"\\Thermal Zone Information(*)\\Temperature", 0, &counter_);
    if (status != ERROR_SUCCESS) {
      status = PdhAddCounterW(query_, L"\\Thermal Zone Information(*)\\Temperature", 0, &counter_);
    }
    if (status != ERROR_SUCCESS) {
      Close();
      return false;
    }
    PdhCollectQueryData(query_);
    initialized_ = true;
    return true;
  }

  double Sample() {
    if (!initialized_) return -1.0;
    if (PdhCollectQueryData(query_) != ERROR_SUCCESS) return -1.0;
    DWORD size = 0;
    DWORD count = 0;
    PDH_STATUS status = PdhGetFormattedCounterArrayW(counter_, PDH_FMT_DOUBLE, &size, &count, nullptr);
    if (static_cast<DWORD>(status) == static_cast<DWORD>(PDH_MORE_DATA) && size > 0) {
      data_.resize(size);
      status = PdhGetFormattedCounterArrayW(
          counter_, PDH_FMT_DOUBLE, &size, &count,
          reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W*>(data_.data()));
    }
    if (status != ERROR_SUCCESS || data_.empty()) return -1.0;
    auto* items = reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W*>(data_.data());
    const DWORD itemCount = std::min<DWORD>(count, static_cast<DWORD>(data_.size() / sizeof(PDH_FMT_COUNTERVALUE_ITEM_W)));
    double hottest = -1.0;
    for (DWORD i = 0; i < itemCount; ++i) {
      if (items[i].FmtValue.CStatus != PDH_CSTATUS_VALID_DATA &&
          items[i].FmtValue.CStatus != PDH_CSTATUS_NEW_DATA) {
        continue;
      }
      const double kelvin = items[i].FmtValue.doubleValue;
      if (!std::isfinite(kelvin)) continue;
      const double celsius = kelvin - 273.15;
      if (celsius >= -20.0 && celsius <= 150.0 && celsius > hottest) hottest = celsius;
    }
    return hottest;
  }

  void Close() {
    if (query_ != nullptr) PdhCloseQuery(query_);
    query_ = nullptr;
    counter_ = nullptr;
    initialized_ = false;
    data_.clear();
  }

 private:
  PDH_HQUERY query_ = nullptr;
  PDH_HCOUNTER counter_ = nullptr;
  bool initialized_ = false;
  std::vector<unsigned char> data_;
};

// ---- NVIDIA GPU telemetry through the driver's nvml.dll ------------------

struct NvmlUtilization {
  unsigned int gpu;
  unsigned int memory;
};

struct NvmlMemory {
  unsigned long long total;
  unsigned long long free;
  unsigned long long used;
};

class NvmlSampler {
 public:
  ~NvmlSampler() { Shutdown(); }

  bool Init() {
    Shutdown();
    library_ = LoadLibraryW(L"nvml.dll");
    if (library_ == nullptr) {
      library_ = LoadLibraryW(L"C:\\Program Files\\NVIDIA Corporation\\NVSMI\\nvml.dll");
    }
    if (library_ == nullptr) return false;

    init_ = reinterpret_cast<InitFn>(GetProcAddress(library_, "nvmlInit_v2"));
    if (init_ == nullptr) init_ = reinterpret_cast<InitFn>(GetProcAddress(library_, "nvmlInit"));
    shutdown_ = reinterpret_cast<ShutdownFn>(GetProcAddress(library_, "nvmlShutdown"));
    count_ = reinterpret_cast<CountFn>(GetProcAddress(library_, "nvmlDeviceGetCount_v2"));
    if (count_ == nullptr) count_ = reinterpret_cast<CountFn>(GetProcAddress(library_, "nvmlDeviceGetCount"));
    handle_ = reinterpret_cast<HandleFn>(GetProcAddress(library_, "nvmlDeviceGetHandleByIndex_v2"));
    if (handle_ == nullptr) handle_ = reinterpret_cast<HandleFn>(GetProcAddress(library_, "nvmlDeviceGetHandleByIndex"));
    name_ = reinterpret_cast<NameFn>(GetProcAddress(library_, "nvmlDeviceGetName"));
    if (init_ == nullptr || shutdown_ == nullptr || count_ == nullptr || handle_ == nullptr || name_ == nullptr) {
      UnloadLibrary();
      return false;
    }
    if (init_() != 0) {
      UnloadLibrary();
      return false;
    }
    nvmlInitialized_ = true;

    unsigned int deviceCount = 0;
    if (count_(&deviceCount) != 0 || deviceCount == 0 || handle_(0, &device_) != 0) {
      Shutdown();
      return false;
    }
    char nameBuffer[160] = {};
    if (name_(device_, nameBuffer, sizeof(nameBuffer)) == 0) {
      gpuName_ = Utf8OrAcpToWide(nameBuffer);
    } else {
      gpuName_.clear();
    }

    utilization_ = reinterpret_cast<UtilizationFn>(GetProcAddress(library_, "nvmlDeviceGetUtilizationRates"));
    temperature_ = reinterpret_cast<TemperatureFn>(GetProcAddress(library_, "nvmlDeviceGetTemperature"));
    memoryInfo_ = reinterpret_cast<MemoryInfoFn>(GetProcAddress(library_, "nvmlDeviceGetMemoryInfo"));
    powerUsage_ = reinterpret_cast<PowerUsageFn>(GetProcAddress(library_, "nvmlDeviceGetPowerUsage"));
    fanSpeed_ = reinterpret_cast<FanSpeedFn>(GetProcAddress(library_, "nvmlDeviceGetFanSpeed"));
    return true;
  }

  bool Available() const { return nvmlInitialized_; }
  const std::wstring& Name() const { return gpuName_; }

  void Sample(Metrics& metrics) {
    metrics.gpuAvailable = nvmlInitialized_;
    metrics.gpuUsage = -1.0;
    metrics.gpuTemp = -1.0;
    metrics.gpuMemTotal = 0;
    metrics.gpuMemUsed = 0;
    metrics.gpuPower = -1.0;
    metrics.gpuFan = 0;
    metrics.gpuFanAvailable = false;
    metrics.gpuName = gpuName_;
    if (!nvmlInitialized_) return;
    if (utilization_ != nullptr) {
      NvmlUtilization utilization = {};
      if (utilization_(device_, &utilization) == 0) {
        metrics.gpuUsage = static_cast<double>(std::min<unsigned int>(utilization.gpu, 100U));
      }
    }
    if (temperature_ != nullptr) {
      unsigned int temperature = 0;
      if (temperature_(device_, 0, &temperature) == 0 && temperature <= 150) {
        metrics.gpuTemp = static_cast<double>(temperature);
      }
    }
    if (memoryInfo_ != nullptr) {
      NvmlMemory memory = {};
      if (memoryInfo_(device_, &memory) == 0 && memory.total > 0) {
        metrics.gpuMemTotal = memory.total;
        metrics.gpuMemUsed = memory.used;
      }
    }
    if (powerUsage_ != nullptr) {
      unsigned int milliwatts = 0;
      if (powerUsage_(device_, &milliwatts) == 0 && milliwatts > 0 && milliwatts < 1000000U) {
        metrics.gpuPower = static_cast<double>(milliwatts) / 1000.0;
      }
    }
    if (fanSpeed_ != nullptr) {
      unsigned int fan = 0;
      if (fanSpeed_(device_, &fan) == 0 && fan <= 100U) {
        metrics.gpuFan = fan;
        metrics.gpuFanAvailable = true;
      }
    }
  }

  void Shutdown() {
    if (nvmlInitialized_ && shutdown_ != nullptr) shutdown_();
    nvmlInitialized_ = false;
    UnloadLibrary();
    gpuName_.clear();
  }

 private:
  using InitFn = int (*)();
  using ShutdownFn = int (*)();
  using CountFn = int (*)(unsigned int*);
  using HandleFn = int (*)(unsigned int, void**);
  using NameFn = int (*)(void*, char*, unsigned int);
  using UtilizationFn = int (*)(void*, NvmlUtilization*);
  using TemperatureFn = int (*)(void*, int, unsigned int*);
  using MemoryInfoFn = int (*)(void*, NvmlMemory*);
  using PowerUsageFn = int (*)(void*, unsigned int*);
  using FanSpeedFn = int (*)(void*, unsigned int*);

  void UnloadLibrary() {
    if (library_ != nullptr) FreeLibrary(library_);
    library_ = nullptr;
    init_ = nullptr;
    shutdown_ = nullptr;
    count_ = nullptr;
    handle_ = nullptr;
    name_ = nullptr;
    utilization_ = nullptr;
    temperature_ = nullptr;
    memoryInfo_ = nullptr;
    powerUsage_ = nullptr;
    fanSpeed_ = nullptr;
    device_ = nullptr;
  }

  HMODULE library_ = nullptr;
  bool nvmlInitialized_ = false;
  void* device_ = nullptr;
  std::wstring gpuName_;
  InitFn init_ = nullptr;
  ShutdownFn shutdown_ = nullptr;
  CountFn count_ = nullptr;
  HandleFn handle_ = nullptr;
  NameFn name_ = nullptr;
  UtilizationFn utilization_ = nullptr;
  TemperatureFn temperature_ = nullptr;
  MemoryInfoFn memoryInfo_ = nullptr;
  PowerUsageFn powerUsage_ = nullptr;
  FanSpeedFn fanSpeed_ = nullptr;
};

// ---- Persistent process-wide samplers ------------------------------------

CpuUsageSampler g_cpuUsage;
CpuTemperatureSampler g_cpuTemperature;
NvmlSampler g_nvml;

// ---- Registry settings ---------------------------------------------------

bool ReadDword(const wchar_t* name, DWORD* value) {
  HKEY key = nullptr;
  if (RegOpenKeyExW(HKEY_CURRENT_USER, kSettingsKey, 0, KEY_READ, &key) != ERROR_SUCCESS) return false;
  DWORD type = 0;
  DWORD size = sizeof(DWORD);
  const LONG result = RegQueryValueExW(key, name, nullptr, &type, reinterpret_cast<LPBYTE>(value), &size);
  RegCloseKey(key);
  return result == ERROR_SUCCESS && type == REG_DWORD && size == sizeof(DWORD);
}

void WriteDword(const wchar_t* name, DWORD value) {
  HKEY key = nullptr;
  if (RegCreateKeyExW(HKEY_CURRENT_USER, kSettingsKey, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr) !=
      ERROR_SUCCESS) {
    return;
  }
  RegSetValueExW(key, name, 0, REG_DWORD, reinterpret_cast<const BYTE*>(&value), sizeof(value));
  RegCloseKey(key);
}

bool ReadString(const wchar_t* name, std::wstring* value) {
  HKEY key = nullptr;
  if (RegOpenKeyExW(HKEY_CURRENT_USER, kSettingsKey, 0, KEY_READ, &key) != ERROR_SUCCESS) return false;
  wchar_t buffer[128] = {};
  DWORD type = 0;
  DWORD size = sizeof(buffer);
  const LONG result = RegQueryValueExW(key, name, nullptr, &type, reinterpret_cast<LPBYTE>(buffer), &size);
  RegCloseKey(key);
  if (result != ERROR_SUCCESS || type != REG_SZ) return false;
  *value = buffer;
  return true;
}

void WriteString(const wchar_t* name, const wchar_t* value) {
  HKEY key = nullptr;
  if (RegCreateKeyExW(HKEY_CURRENT_USER, kSettingsKey, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr) !=
      ERROR_SUCCESS) {
    return;
  }
  RegSetValueExW(key, name, 0, REG_SZ, reinterpret_cast<const BYTE*>(value),
                 static_cast<DWORD>((wcslen(value) + 1) * sizeof(wchar_t)));
  RegCloseKey(key);
}

void DeleteStringValue(const wchar_t* name) {
  HKEY key = nullptr;
  if (RegOpenKeyExW(HKEY_CURRENT_USER, kSettingsKey, 0, KEY_SET_VALUE, &key) == ERROR_SUCCESS) {
    RegDeleteValueW(key, name);
    RegCloseKey(key);
  }
}

void SaveWindowPosition(int x, int y) {
  HKEY key = nullptr;
  if (RegCreateKeyExW(HKEY_CURRENT_USER, kSettingsKey, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr) !=
      ERROR_SUCCESS) {
    return;
  }
  DWORD dx = static_cast<DWORD>(x);
  DWORD dy = static_cast<DWORD>(y);
  RegSetValueExW(key, L"X", 0, REG_DWORD, reinterpret_cast<const BYTE*>(&dx), sizeof(dx));
  RegSetValueExW(key, L"Y", 0, REG_DWORD, reinterpret_cast<const BYTE*>(&dy), sizeof(dy));
  RegCloseKey(key);
}

std::wstring ModulePath() {
  wchar_t buffer[MAX_PATH] = {};
  GetModuleFileNameW(nullptr, buffer, MAX_PATH);
  return buffer;
}

bool IsAutoStartEnabled() {
  HKEY key = nullptr;
  if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunKey, 0, KEY_READ, &key) != ERROR_SUCCESS) return false;
  wchar_t buffer[1024] = {};
  DWORD type = 0;
  DWORD size = sizeof(buffer);
  const LONG result = RegQueryValueExW(key, kRunValue, nullptr, &type, reinterpret_cast<LPBYTE>(buffer), &size);
  RegCloseKey(key);
  if (result != ERROR_SUCCESS || type != REG_SZ) return false;
  const std::wstring expected = L"\"" + ModulePath() + L"\"";
  return _wcsicmp(buffer, expected.c_str()) == 0;
}

bool SetAutoStart(bool enabled) {
  HKEY key = nullptr;
  if (RegCreateKeyExW(HKEY_CURRENT_USER, kRunKey, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr) !=
      ERROR_SUCCESS) {
    return false;
  }
  LONG result = ERROR_SUCCESS;
  if (enabled) {
    const std::wstring command = L"\"" + ModulePath() + L"\"";
    result = RegSetValueExW(key, kRunValue, 0, REG_SZ, reinterpret_cast<const BYTE*>(command.c_str()),
                            static_cast<DWORD>((command.size() + 1) * sizeof(wchar_t)));
  } else {
    result = RegDeleteValueW(key, kRunValue);
    if (result == ERROR_FILE_NOT_FOUND) result = ERROR_SUCCESS;
  }
  RegCloseKey(key);
  return result == ERROR_SUCCESS;
}

void LoadSettings() {
  DWORD topmost = 1;
  if (ReadDword(L"Topmost", &topmost)) g.topmost = topmost != 0;
  DWORD opacity = kDefaultOpacity;
  if (ReadDword(L"Opacity", &opacity) && opacity >= kMinOpacity && opacity <= kMaxOpacity) {
    g.opacityPercent = static_cast<int>(opacity);
  }
  DWORD sizePercent = kDefaultSizePercent;
  if (ReadDword(L"SizePercent", &sizePercent) && sizePercent >= kMinSizePercent && sizePercent <= kMaxSizePercent) {
    g.sizePercent = static_cast<int>(sizePercent);
  }
  DWORD bgColor = static_cast<DWORD>(kDefaultBgColor);
  if (ReadDword(L"BgColor", &bgColor)) g.bgColor = static_cast<COLORREF>(bgColor);
  DWORD tokenPeriod = kTokenDay;
  if (ReadDword(L"TokenPeriod", &tokenPeriod) && tokenPeriod <= kTokenYear) {
    g.tokenPeriod = static_cast<int>(tokenPeriod);
  }
  DWORD x = 0;
  DWORD y = 0;
  if (ReadDword(L"X", &x) && ReadDword(L"Y", &y)) {
    g.savedX = static_cast<int>(x);
    g.savedY = static_cast<int>(y);
    g.hasSavedPosition = true;
  }
  g.autoStart = IsAutoStartEnabled();
  std::wstring auth;
  if (ReadString(L"AuthMode", &auth)) {
    if (_wcsicmp(auth.c_str(), L"permanent") == 0) {
      g.authMode = kAuthPermanent;
    } else if (_wcsicmp(auth.c_str(), L"denied") == 0) {
      g.authMode = kAuthDenied;
    }
  }
}

// ---- System info ---------------------------------------------------------

void ReadCpuInfo() {
  SYSTEM_INFO systemInfo = {};
  GetSystemInfo(&systemInfo);
  g.threads = systemInfo.dwNumberOfProcessors > 0 ? static_cast<int>(systemInfo.dwNumberOfProcessors) : 1;
  g.cores = g.threads;

  DWORD length = 0;
  GetLogicalProcessorInformation(nullptr, &length);
  if (length > 0) {
    std::vector<SYSTEM_LOGICAL_PROCESSOR_INFORMATION> buffer(
        length / sizeof(SYSTEM_LOGICAL_PROCESSOR_INFORMATION));
    if (!buffer.empty() && GetLogicalProcessorInformation(buffer.data(), &length)) {
      int count = 0;
      const size_t validCount =
          std::min(buffer.size(), static_cast<size_t>(length) / sizeof(SYSTEM_LOGICAL_PROCESSOR_INFORMATION));
      for (size_t i = 0; i < validCount; ++i) {
        if (buffer[i].Relationship == RelationProcessorCore) ++count;
      }
      if (count > 0) g.cores = count;
    }
  }

  wchar_t name[512] = {};
  DWORD size = sizeof(name);
  DWORD type = 0;
  HKEY key = nullptr;
  if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", 0, KEY_READ, &key) ==
      ERROR_SUCCESS) {
    if (RegQueryValueExW(key, L"ProcessorNameString", nullptr, &type, reinterpret_cast<LPBYTE>(name), &size) ==
            ERROR_SUCCESS &&
        type == REG_SZ) {
      name[(sizeof(name) / sizeof(wchar_t)) - 1] = L'\0';
      g.cpuName = TrimRight(name);
    }
    RegCloseKey(key);
  }
  if (g.cpuName.empty()) g.cpuName = L"CPU";
}

void ReadMemory(Metrics& metrics) {
  MEMORYSTATUSEX status = {};
  status.dwLength = sizeof(status);
  if (GlobalMemoryStatusEx(&status)) {
    metrics.memTotal = status.ullTotalPhys;
    metrics.memAvail = status.ullAvailPhys;
    metrics.memUsage = status.ullTotalPhys > 0
                           ? (1.0 - static_cast<double>(status.ullAvailPhys) /
                                        static_cast<double>(status.ullTotalPhys)) *
                                 100.0
                           : -1.0;
  }
}

uint64_t NowUnixMs() {
  return static_cast<uint64_t>(
      std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch())
          .count());
}

bool ReadSensorBridge(Metrics& metrics) {
  HANDLE mapping = OpenFileMappingW(FILE_MAP_READ, FALSE, kSensorMapName);
  if (mapping == nullptr) return false;
  void* view = MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, sizeof(SensorSharedMemory));
  if (view == nullptr) {
    CloseHandle(mapping);
    return false;
  }
  SensorSharedMemory data = {};
  std::memcpy(&data, view, sizeof(data));
  UnmapViewOfFile(view);
  CloseHandle(mapping);
  if (data.magic != kSensorMagic || data.version != kSensorVersion) return false;
  const uint64_t now = NowUnixMs();
  if (now < data.timeMs || now - data.timeMs > 10000ULL) return false;
  if (data.status == 0 && std::isfinite(data.tempC) && data.tempC >= 0.0 && data.tempC <= 150.0) {
    metrics.cpuTemp = data.tempC;
    g.lastGoodCpuTemp = data.tempC;
    g.lastGoodCpuTempAt = now;
    return true;
  }
  return false;
}

void SignalSensorStop() {
  HANDLE event = OpenEventW(EVENT_MODIFY_STATE, FALSE, kSensorStopEvent);
  if (event != nullptr) {
    SetEvent(event);
    CloseHandle(event);
  }
}

void ResetSensorStopEvent() {
  HANDLE event = CreateEventW(nullptr, TRUE, FALSE, kSensorStopEvent);
  if (event != nullptr) {
    ResetEvent(event);
    CloseHandle(event);
  }
}

std::wstring ExecutableDirectory() {
  const std::wstring path = ModulePath();
  const size_t slash = path.find_last_of(L"\\/");
  return slash == std::wstring::npos ? L"." : path.substr(0, slash);
}

bool ReadDshMetrics(DshMetrics& target) {
  target = DshMetrics{};
  const std::wstring path = ExecutableDirectory() + L"\\dsh-metrics.txt";
  HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                            nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (file == INVALID_HANDLE_VALUE) return false;
  LARGE_INTEGER fileSize = {};
  if (!GetFileSizeEx(file, &fileSize) || fileSize.QuadPart <= 0 || fileSize.QuadPart > 262144) {
    CloseHandle(file);
    return false;
  }
  std::string bytes(static_cast<size_t>(fileSize.QuadPart), '\0');
  DWORD received = 0;
  const BOOL ok = ReadFile(file, &bytes[0], static_cast<DWORD>(bytes.size()), &received, nullptr);
  CloseHandle(file);
  if (!ok) return false;
  bytes.resize(received);
  bytes.push_back('\0');

  DshMetrics parsed;
  bool magic = false;
  uint64_t timestamp = 0;
  size_t cursor = 0;
  while (cursor < bytes.size() - 1) {
    size_t end = bytes.find('\n', cursor);
    if (end == std::string::npos) end = bytes.size() - 1;
    const std::wstring line = TrimRight(Utf8OrAcpToWide(bytes.substr(cursor, end - cursor).c_str()));
    cursor = end + 1;
    if (!magic) {
      if (line != L"DSHM3") return false;
      magic = true;
      continue;
    }
    const size_t eq = line.find(L'=');
    if (eq == std::wstring::npos) continue;
    const std::wstring key = line.substr(0, eq);
    const std::wstring value = line.substr(eq + 1);
    if (key == L"ts") {
      timestamp = static_cast<uint64_t>(std::wcstoull(value.c_str(), nullptr, 10));
    } else if (key == L"throughput") {
      const double throughput = std::wcstod(value.c_str(), nullptr);
      parsed.throughput = std::isfinite(throughput) && throughput >= 0.0 ? throughput : -1.0;
    } else if (key == L"balanceState") {
      parsed.balanceState = value;
    } else if (key == L"balanceMain") {
      parsed.balanceMain = value;
    } else if (key == L"balanceBonus") {
      parsed.balanceBonus = value;
    } else if (key == L"balanceUpdated") {
      parsed.balanceUpdated = static_cast<uint64_t>(std::wcstoull(value.c_str(), nullptr, 10));
    } else if (key == L"historyState") {
      parsed.historyState = value;
    } else if (key == L"day" || key == L"month" || key == L"year") {
      const size_t tab = value.find(L'\t');
      if (tab == std::wstring::npos) continue;
      TokenUsageBucket bucket;
      bucket.label = value.substr(0, tab);
      bucket.tokens = static_cast<unsigned long long>(std::wcstoull(value.c_str() + tab + 1, nullptr, 10));
      if (key == L"day") parsed.dayUsage.push_back(std::move(bucket));
      else if (key == L"month") parsed.monthUsage.push_back(std::move(bucket));
      else parsed.yearUsage.push_back(std::move(bucket));
    }
  }
  if (!magic || timestamp == 0) return false;
  const uint64_t now = NowUnixMs();
  if (now < timestamp || now - timestamp > 15000ULL) return false;
  parsed.available = true;
  target = std::move(parsed);
  return true;
}

std::wstring SensorHelperPath() {
  const std::wstring beside = ExecutableDirectory() + L"\\SensorBridge.exe";
  if (GetFileAttributesW(beside.c_str()) != INVALID_FILE_ATTRIBUTES) return beside;
  wchar_t localAppData[MAX_PATH] = {};
  if (GetEnvironmentVariableW(L"LOCALAPPDATA", localAppData, MAX_PATH) > 0) {
    return std::wstring(localAppData) + L"\\Programs\\SystemMonitorWidget\\SensorBridge.exe";
  }
  return beside;
}

bool WaitProcess(HANDLE process, DWORD timeoutMs, DWORD* exitCode) {
  if (WaitForSingleObject(process, timeoutMs) != WAIT_OBJECT_0) return false;
  DWORD code = 0;
  if (exitCode != nullptr) {
    if (GetExitCodeProcess(process, &code)) *exitCode = code;
  }
  return true;
}

bool RunHelperElevated(const wchar_t* parameters, bool waitForExit, DWORD* exitCode) {
  const std::wstring helper = SensorHelperPath();
  if (GetFileAttributesW(helper.c_str()) == INVALID_FILE_ATTRIBUTES) return false;
  SHELLEXECUTEINFOW info = {};
  info.cbSize = sizeof(info);
  info.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_FLAG_NO_UI;
  info.lpVerb = L"runas";
  info.lpFile = helper.c_str();
  info.lpParameters = parameters;
  info.nShow = SW_HIDE;
  if (!ShellExecuteExW(&info)) return false;
  if (waitForExit && info.hProcess != nullptr) {
    DWORD code = 1;
    const bool finished = WaitProcess(info.hProcess, 30000, &code);
    if (exitCode != nullptr) *exitCode = code;
    if (!finished) {
      TerminateProcess(info.hProcess, 1);
    }
    if (!finished) {
      CloseHandle(info.hProcess);
      return false;
    }
  }
  if (info.hProcess != nullptr) CloseHandle(info.hProcess);
  return true;
}

bool RunHiddenCommand(const std::wstring& command, DWORD timeoutMs, DWORD* exitCode) {
  std::vector<wchar_t> buffer(command.begin(), command.end());
  buffer.push_back(L'\0');
  STARTUPINFOW startup = {};
  startup.cb = sizeof(startup);
  PROCESS_INFORMATION process = {};
  if (!CreateProcessW(nullptr, buffer.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &startup,
                      &process)) {
    return false;
  }
  const bool finished = WaitProcess(process.hProcess, timeoutMs, exitCode);
  if (!finished) TerminateProcess(process.hProcess, 1);
  CloseHandle(process.hThread);
  CloseHandle(process.hProcess);
  return finished;
}

bool StartScheduledSensor() {
  ResetSensorStopEvent();
  DWORD exitCode = 1;
  const std::wstring command = std::wstring(L"schtasks.exe /Run /TN \"") + kSensorTaskName + L"\"";
  return RunHiddenCommand(command, 8000, &exitCode) && exitCode == 0;
}

void AppendHistory() {
  const double values[kMetricCount] = {
      g.metrics.cpuTemp, g.metrics.cpuUsage, g.metrics.memUsage, g.metrics.gpuTemp,
      g.metrics.gpuUsage, -1.0, -1.0};
  for (int metric = 0; metric < kMetricCount; ++metric) {
    for (int i = kHistorySamples - 1; i > 0; --i) {
      g.history[metric][i] = g.history[metric][i - 1];
    }
    g.history[metric][0] = values[metric];
  }
  if (g.historyCount < kHistorySamples) ++g.historyCount;
}

void RefreshMetrics() {
  Metrics& m = g.metrics;
  const double cpuUsage = g_cpuUsage.Sample();
  if (cpuUsage >= 0.0) m.cpuUsage = cpuUsage;
  m.cpuTempAuthorized = g.authMode == kAuthTemporary || g.authMode == kAuthPermanent;
  m.cpuTemp = -1.0;
  const uint64_t now = NowUnixMs();
  if (m.cpuTempAuthorized) {
    if (!ReadSensorBridge(m)) {
      if (g.lastGoodCpuTemp >= 0.0 && g.lastGoodCpuTempAt > 0 && now >= g.lastGoodCpuTempAt &&
          now - g.lastGoodCpuTempAt <= 45000ULL) {
        m.cpuTemp = g.lastGoodCpuTemp;
      } else {
        g.lastGoodCpuTemp = -1.0;
      }
      if (g.authMode == kAuthPermanent && g.lastSensorRestartAttempt > 0 && now >= g.lastSensorRestartAttempt &&
          now - g.lastSensorRestartAttempt >= 8000ULL) {
        g.lastSensorRestartAttempt = now;
        StartScheduledSensor();
      }
    }
  } else {
    g.lastGoodCpuTemp = -1.0;
    g.lastGoodCpuTempAt = 0;
  }
  ReadMemory(m);
  g_nvml.Sample(m);
  ReadDshMetrics(g.dsh);
  AppendHistory();
}

// ---- Drawing -------------------------------------------------------------

double Clamp01(double value) {
  if (value < 0.0) return 0.0;
  if (value > 1.0) return 1.0;
  return value;
}

COLORREF LerpColor(COLORREF a, COLORREF b, double t) {
  t = Clamp01(t);
  const auto channel = [t](int from, int to) {
    return static_cast<int>(std::lround(from + (to - from) * t));
  };
  return RGB(channel(GetRValue(a), GetRValue(b)), channel(GetGValue(a), GetGValue(b)),
             channel(GetBValue(a), GetBValue(b)));
}

COLORREF LightenColor(COLORREF color, double amount) {
  return LerpColor(color, RGB(255, 255, 255), amount);
}

COLORREF BgColor() {
  return g.bgColor;
}

COLORREF HoverBgColor() {
  return LerpColor(g.bgColor, RGB(0, 0, 0), 0.34);
}

COLORREF BorderColor() {
  return LightenColor(g.bgColor, 0.18);
}

COLORREF PercentColor(double percent) {
  percent = std::max(0.0, std::min(100.0, percent));
  if (percent <= 50.0) return LerpColor(kGradientGreen, kGradientAmber, percent / 50.0);
  return LerpColor(kGradientAmber, kGradientDarkRed, (percent - 50.0) / 50.0);
}

double MetricPercent(MetricId id, double value) {
  if (!std::isfinite(value) || value < 0.0) return -1.0;
  switch (id) {
    case kCpuTemp:
    case kGpuTemp:
      return Clamp01((value - 30.0) / 70.0) * 100.0;
    case kCpuUse:
    case kGpuUse:
    case kMemUse:
      return std::max(0.0, std::min(100.0, value));
    case kTokenSpeed:
    case kBalance:
      return -1.0;
  }
  return -1.0;
}

double MetricValue(MetricId id) {
  switch (id) {
    case kCpuTemp:
      return g.metrics.cpuTemp;
    case kCpuUse:
      return g.metrics.cpuUsage;
    case kMemUse:
      return g.metrics.memUsage;
    case kGpuTemp:
      return g.metrics.gpuTemp;
    case kGpuUse:
      return g.metrics.gpuUsage;
    case kTokenSpeed:
      return g.dsh.available ? g.dsh.throughput : -1.0;
    case kBalance:
      return g.dsh.available && g.dsh.balanceState == L"ready" && !g.dsh.balanceMain.empty() ? 0.0 : -1.0;
  }
  return -1.0;
}

COLORREF MetricColor(MetricId id, double value) {
  if (id == kTokenSpeed) return std::isfinite(value) && value >= 0.0 ? kDshGold : kColorGray;
  if (id == kBalance) return value >= 0.0 ? kDshCyan : kColorGray;
  const double percent = MetricPercent(id, value);
  return percent < 0.0 ? kColorGray : PercentColor(percent);
}

COLORREF ReadableMetricColor(MetricId id, double value) {
  if (id == kTokenSpeed) return std::isfinite(value) && value >= 0.0 ? kDshGold : kColorGray;
  if (id == kBalance) return value >= 0.0 ? kDshCyan : kColorGray;
  const double percent = MetricPercent(id, value);
  return percent < 0.0 ? kColorGray : LightenColor(PercentColor(percent), 0.26);
}

double MetricFraction(MetricId id, double value) {
  const double percent = MetricPercent(id, value);
  return percent < 0.0 ? -1.0 : percent / 100.0;
}

void DrawThermometerIcon(HDC dc, int x, int y, COLORREF color) {
  HPEN pen = CreatePen(PS_SOLID, 1, color);
  HBRUSH brush = CreateSolidBrush(color);
  HGDIOBJ oldPen = SelectObject(dc, pen);
  HGDIOBJ oldBrush = SelectObject(dc, brush);
  RoundRect(dc, x + S(6), y + S(1), x + S(11), y + S(12), S(4), S(4));
  Ellipse(dc, x + S(4), y + S(8), x + S(13), y + S(16));
  SelectObject(dc, GetStockObject(NULL_PEN));
  HBRUSH innerBrush = CreateSolidBrush(BgColor());
  HGDIOBJ oldInnerBrush = SelectObject(dc, innerBrush);
  Ellipse(dc, x + S(7), y + S(11), x + S(10), y + S(14));
  SelectObject(dc, oldInnerBrush);
  DeleteObject(innerBrush);
  SelectObject(dc, oldBrush);
  SelectObject(dc, oldPen);
  DeleteObject(brush);
  DeleteObject(pen);
}

void DrawCpuChipIcon(HDC dc, int x, int y, COLORREF color) {
  const int penWidth = std::max(1, S(2));
  HPEN pen = CreatePen(PS_SOLID, penWidth, color);
  HGDIOBJ oldPen = SelectObject(dc, pen);
  HGDIOBJ oldBrush = SelectObject(dc, GetStockObject(NULL_BRUSH));
  Rectangle(dc, x + S(4), y + S(4), x + S(12), y + S(12));
  for (int pin = 6; pin <= 10; pin += 2) {
    MoveToEx(dc, x + S(pin), y + S(1), nullptr);
    LineTo(dc, x + S(pin), y + S(4));
    MoveToEx(dc, x + S(pin), y + S(12), nullptr);
    LineTo(dc, x + S(pin), y + S(15));
    MoveToEx(dc, x + S(1), y + S(pin), nullptr);
    LineTo(dc, x + S(4), y + S(pin));
    MoveToEx(dc, x + S(12), y + S(pin), nullptr);
    LineTo(dc, x + S(15), y + S(pin));
  }
  SelectObject(dc, oldBrush);
  SelectObject(dc, oldPen);
  DeleteObject(pen);
  FillRectSolid(dc, x + S(7), y + S(7), x + S(10), y + S(10), color);
}

void DrawRamIcon(HDC dc, int x, int y, COLORREF color) {
  const int penWidth = std::max(1, S(2));
  HPEN pen = CreatePen(PS_SOLID, penWidth, color);
  HGDIOBJ oldPen = SelectObject(dc, pen);
  HGDIOBJ oldBrush = SelectObject(dc, GetStockObject(NULL_BRUSH));
  RoundRect(dc, x + S(2), y + S(4), x + S(14), y + S(12), S(2), S(2));
  for (int pin : {4, 7, 10, 13}) {
    MoveToEx(dc, x + S(pin), y + S(12), nullptr);
    LineTo(dc, x + S(pin), y + S(15));
  }
  SelectObject(dc, oldBrush);
  SelectObject(dc, oldPen);
  DeleteObject(pen);
  FillRectSolid(dc, x + S(4), y + S(7), x + S(6), y + S(10), color);
  FillRectSolid(dc, x + S(7), y + S(7), x + S(9), y + S(10), color);
  FillRectSolid(dc, x + S(10), y + S(7), x + S(12), y + S(10), color);
}

void DrawGpuIcon(HDC dc, int x, int y, COLORREF color) {
  const int penWidth = std::max(1, S(2));
  HPEN pen = CreatePen(PS_SOLID, penWidth, color);
  HGDIOBJ oldPen = SelectObject(dc, pen);
  HGDIOBJ oldBrush = SelectObject(dc, GetStockObject(NULL_BRUSH));
  RoundRect(dc, x + S(2), y + S(3), x + S(14), y + S(12), S(2), S(2));
  Ellipse(dc, x + S(5), y + S(5), x + S(11), y + S(11));
  for (int pin : {4, 8, 12}) {
    MoveToEx(dc, x + S(pin), y + S(12), nullptr);
    LineTo(dc, x + S(pin), y + S(15));
  }
  SelectObject(dc, oldBrush);
  SelectObject(dc, oldPen);
  DeleteObject(pen);
  FillRectSolid(dc, x + S(7), y + S(7), x + S(9), y + S(9), color);
}

void DrawTokenSpeedIcon(HDC dc, int x, int y, COLORREF color) {
  POINT bolt[] = {
      {x + S(9), y + S(1)},  {x + S(3), y + S(9)},  {x + S(7), y + S(9)},
      {x + S(6), y + S(15)}, {x + S(13), y + S(7)}, {x + S(9), y + S(7)},
  };
  HPEN pen = CreatePen(PS_SOLID, 1, color);
  HBRUSH brush = CreateSolidBrush(color);
  HGDIOBJ oldPen = SelectObject(dc, pen);
  HGDIOBJ oldBrush = SelectObject(dc, brush);
  Polygon(dc, bolt, static_cast<int>(sizeof(bolt) / sizeof(bolt[0])));
  SelectObject(dc, oldBrush);
  SelectObject(dc, oldPen);
  DeleteObject(brush);
  DeleteObject(pen);
}

void DrawBalanceWalletIcon(HDC dc, int x, int y, COLORREF color) {
  HPEN pen = CreatePen(PS_SOLID, std::max(1, S(2)), color);
  HGDIOBJ oldPen = SelectObject(dc, pen);
  HGDIOBJ oldBrush = SelectObject(dc, GetStockObject(NULL_BRUSH));
  RoundRect(dc, x + S(1), y + S(4), x + S(15), y + S(14), S(3), S(3));
  SelectObject(dc, oldBrush);
  SelectObject(dc, oldPen);
  DeleteObject(pen);
  FillRectSolid(dc, x + S(10), y + S(7), x + S(14), y + S(11), color);
}

void DrawMetricIcon(HDC dc, MetricId id, int x, int y, COLORREF color) {
  switch (id) {
    case kCpuTemp:
    case kGpuTemp:
      DrawThermometerIcon(dc, x, y, color);
      break;
    case kCpuUse:
      DrawCpuChipIcon(dc, x, y, color);
      break;
    case kMemUse:
      DrawRamIcon(dc, x, y, color);
      break;
    case kGpuUse:
      DrawGpuIcon(dc, x, y, color);
      break;
    case kTokenSpeed:
      DrawTokenSpeedIcon(dc, x, y, color);
      break;
    case kBalance:
      DrawBalanceWalletIcon(dc, x, y, color);
      break;
  }
}

void DrawMainContent(HDC dc, int width, int height) {
  FillRectSolid(dc, 0, 0, width, height, BgColor());
  const int radius = S(20);
  HPEN borderPen = CreatePen(PS_SOLID, std::max(1, S(1)), BorderColor());
  HGDIOBJ oldPen = SelectObject(dc, borderPen);
  HGDIOBJ oldBrush = SelectObject(dc, GetStockObject(NULL_BRUSH));
  RoundRect(dc, 0, 0, width, height, radius, radius);
  SelectObject(dc, oldBrush);
  SelectObject(dc, oldPen);
  DeleteObject(borderPen);

  const int cellWidth = S(104);
  const int dividerTop = S(13);
  const int dividerBottom = height - S(13);
  const int progressTop = height - S(10);
  const int progressBottom = height - S(7);

  for (int i = 0; i < kMetricCount; ++i) {
    const int cellX = cellWidth * i;
    const MetricId id = static_cast<MetricId>(i);
    const double value = MetricValue(id);
    const COLORREF color = MetricColor(id, value);
    const COLORREF textColor = ReadableMetricColor(id, value);
    if (i > 0) {
      FillRectSolid(dc, cellX, dividerTop, cellX + std::max(1, S(1)), dividerBottom, kColorDivider);
    }
    const int iconX = cellX + S(10);
    const int iconY = S(10);
    DrawMetricIcon(dc, id, iconX, iconY, color);
    DrawTextBlock(dc, kMetricLabels[i], cellX + S(30), S(8), cellWidth - S(33), S(19), g.labelFont, kColorLabel,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

    std::wstring valueText;
    if (id == kCpuTemp || id == kGpuTemp) {
      valueText = FormatTemp(value);
    } else if (id == kTokenSpeed) {
      valueText = FormatTokenSpeed(value);
    } else if (id == kBalance) {
      valueText = value >= 0.0 && !g.dsh.balanceMain.empty() ? g.dsh.balanceMain : L"--";
    } else {
      valueText = FormatPct(value);
    }
    DrawTextBlock(dc, valueText, cellX + S(10), S(27), cellWidth - S(16), S(29), g.valueFont, textColor,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

    const double fraction = MetricFraction(id, value);
    if (fraction >= 0.0) {
      const int trackLeft = cellX + S(10);
      const int trackRight = cellX + cellWidth - S(10);
      FillRectSolid(dc, trackLeft, progressTop, trackRight, progressBottom, kColorTrack);
      const int filled = static_cast<int>(std::lround(static_cast<double>(trackRight - trackLeft) * fraction));
      if (filled > 0) FillRectSolid(dc, trackLeft, progressTop, trackLeft + filled, progressBottom, color);
    }
  }
}

std::wstring FormatMetricValue(MetricId id, double value) {
  if (id == kTokenSpeed) return FormatTokenSpeed(value);
  return (id == kCpuTemp || id == kGpuTemp) ? FormatTemp(value) : FormatPct(value);
}

std::wstring MetricTitle(MetricId id) {
  switch (id) {
    case kCpuTemp:
      if (g.authMode == kAuthTemporary) return L"CPU 温度 · 临时封装传感器";
      if (g.authMode == kAuthPermanent) return L"CPU 温度 · 封装传感器";
      if (g.authMode == kAuthDenied) return L"CPU 温度 · 未授权";
      return L"CPU 温度 · 未授权";
    case kCpuUse:
      return L"CPU 占用率";
    case kMemUse:
      return L"内存占用率";
    case kGpuTemp:
      return L"显卡温度";
    case kGpuUse:
      return L"显卡占用率";
    case kTokenSpeed:
      return L"瞬时 Token 速度 · tok/s";
    case kBalance:
      return L"DeepSeek 账户余额";
  }
  return L"";
}

struct MetricStats {
  int count = 0;
  double minimum = 0.0;
  double maximum = 0.0;
  double average = 0.0;
};

MetricStats ComputeStats(MetricId id) {
  MetricStats stats;
  double sum = 0.0;
  for (int i = 0; i < g.historyCount; ++i) {
    const double value = g.history[id][i];
    if (!std::isfinite(value) || value < 0.0) continue;
    if (stats.count == 0) {
      stats.minimum = value;
      stats.maximum = value;
    } else {
      stats.minimum = std::min(stats.minimum, value);
      stats.maximum = std::max(stats.maximum, value);
    }
    sum += value;
    ++stats.count;
  }
  if (stats.count > 0) stats.average = sum / stats.count;
  return stats;
}

void ChartDomain(MetricId id, double* low, double* high) {
  if (id == kCpuTemp || id == kGpuTemp) {
    *low = 20.0;
    *high = 100.0;
  } else if (id == kTokenSpeed) {
    *low = 0.0;
    double peak = 0.0;
    for (int i = 0; i < g.historyCount; ++i) {
      const double value = g.history[id][i];
      if (std::isfinite(value) && value > peak) peak = value;
    }
    *high = std::max(10.0, std::ceil(peak * 1.25 / 10.0) * 10.0);
  } else {
    *low = 0.0;
    *high = 100.0;
  }
}

std::wstring FormatAxisValue(MetricId id, double value) {
  if (id == kCpuTemp || id == kGpuTemp) return std::to_wstring(static_cast<int>(std::lround(value))) + L"°C";
  if (id == kTokenSpeed) return std::to_wstring(static_cast<int>(std::lround(value)));
  return std::to_wstring(static_cast<int>(std::lround(value))) + L"%";
}

void DrawBalanceHoverContent(HDC dc, int width, int height, int left, int right) {
  (void)width;
  DrawTextBlock(dc, L"DeepSeek 账户余额", left, S(8), S(240), S(22), g.titleFont, kColorText,
                DT_LEFT | DT_VCENTER | DT_SINGLELINE);
  DrawTextBlock(dc, L"充值余额", right - S(100), S(8), S(100), S(22), g.smallFont, kColorMuted,
                DT_RIGHT | DT_VCENTER | DT_SINGLELINE);

  const std::wstring state = g.dsh.balanceState;
  if (g.dsh.available && state == L"ready" && !g.dsh.balanceMain.empty()) {
    DrawTextBlock(dc, g.dsh.balanceMain, left, S(38), right - left, S(44), g.valueFont, kDshCyan,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    FillRectSolid(dc, left, S(92), right, S(92) + std::max(1, S(1)), kColorDivider);
    DrawTextBlock(dc, L"赠送余额", left, S(108), S(120), S(24), g.bodyFont, kColorLabel,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    DrawTextBlock(dc, g.dsh.balanceBonus.empty() ? L"无" : g.dsh.balanceBonus, left + S(128), S(108),
                  right - left - S(128), S(24), g.titleFont, kDshCyan,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    DrawTextBlock(dc, L"账户状态", left, S(142), S(120), S(24), g.bodyFont, kColorLabel,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    DrawTextBlock(dc, L"已登录 · 自动刷新", left + S(128), S(142), right - left - S(128), S(24), g.titleFont,
                  kDshCyan, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    DrawTextBlock(dc, L"余额来自 DeepSeek 账户，每 60 秒刷新一次。", left, height - S(38), right - left, S(22),
                  g.smallFont, kColorMuted, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    return;
  }

  std::wstring message = L"正在读取 DeepSeek 账户余额…";
  std::wstring hint = L"余额每 60 秒自动刷新";
  if (!g.dsh.available || state == L"unavailable") {
    message = L"当前环境未提供 DeepSeek 账户服务";
    hint = L"登录 DeepSeek 账户后可在悬浮窗查看余额";
  } else if (state == L"signed-out") {
    message = L"未登录 DeepSeek 账户";
    hint = L"请在 DSH 账户设置中登录";
  } else if (state == L"failed") {
    message = L"余额暂时获取失败";
    hint = L"将在 60 秒内自动重试";
  }
  DrawTextBlock(dc, message, left, S(78), right - left, S(34), g.titleFont, kColorText,
                DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
  DrawTextBlock(dc, hint, left, S(122), right - left, S(24), g.bodyFont, kColorMuted,
                DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

void DrawTokenUsageHoverContent(HDC dc, int width, int height, int left, int right) {
  (void)width;
  const int period = std::max(static_cast<int>(kTokenDay), std::min(static_cast<int>(kTokenYear), g.tokenPeriod));
  const std::vector<TokenUsageBucket>& buckets = period == kTokenDay
      ? g.dsh.dayUsage
      : period == kTokenMonth ? g.dsh.monthUsage : g.dsh.yearUsage;
  const wchar_t* periodNames[] = {L"按日", L"按月", L"按年"};
  const wchar_t* rangeNames[] = {L"最近 30 天", L"最近 12 个月", L"最近 5 年"};
  const wchar_t* tabs[] = {L"日", L"月", L"年"};

  DrawTextBlock(dc, L"Token 消耗量", left, S(8), right - left - S(170), S(22), g.titleFont, kColorText,
                DT_LEFT | DT_VCENTER | DT_SINGLELINE);
  for (int i = 0; i < 3; ++i) {
    const int tabLeft = right - S(150) + i * S(50);
    DrawTextBlock(dc, tabs[i], tabLeft, S(6), S(42), S(24), g.titleFont,
                  i == period ? kDshGold : kColorMuted, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    if (i == period) FillRectSolid(dc, tabLeft + S(10), S(31), tabLeft + S(32), S(33), kDshGold);
  }

  double total = 0.0;
  double maximum = 0.0;
  for (const TokenUsageBucket& bucket : buckets) {
    const double value = static_cast<double>(bucket.tokens);
    total += value;
    if (value > maximum) maximum = value;
  }
  DrawTextBlock(dc, L"合计", left, S(34), S(42), S(26), g.bodyFont, kColorLabel,
                DT_LEFT | DT_VCENTER | DT_SINGLELINE);
  DrawTextBlock(dc, FormatTokenAmount(total), left + S(44), S(31), S(150), S(29), g.valueFont, kDshGold,
                DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
  DrawTextBlock(dc, std::wstring(periodNames[period]) + L" · " + rangeNames[period], left + S(196), S(35),
                right - left - S(196), S(22), g.smallFont, kColorMuted,
                DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

  const int plotLeft = left + S(50);
  const int plotRight = right;
  const int plotTop = S(68);
  const int plotBottom = height - S(34);
  const COLORREF plotBg = LerpColor(g.bgColor, RGB(0, 0, 0), 0.55);
  FillRectSolid(dc, plotLeft, plotTop, plotRight, plotBottom, plotBg);

  const bool loading = g.dsh.available && (g.dsh.historyState == L"loading" || g.dsh.historyState.empty());
  const bool unavailable = !g.dsh.available || g.dsh.historyState == L"unavailable";
  const bool failed = g.dsh.available && g.dsh.historyState == L"error";
  const bool drawable = !loading && !unavailable && !failed && buckets.size() > 0 && maximum > 0.0;
  const double high = drawable ? maximum * 1.08 : 1.0;

  for (int row = 0; row <= 2; ++row) {
    const int y = plotTop + (plotBottom - plotTop) * row / 2;
    FillRectSolid(dc, plotLeft, y, plotRight, y + std::max(1, S(1)), kColorDivider);
    const double axisValue = high - (high * row) / 2.0;
    DrawTextBlock(dc, FormatTokenAmount(axisValue), S(3), y - S(8), plotLeft - S(8), S(16), g.smallFont,
                  kColorMuted, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
  }

  const int count = static_cast<int>(buckets.size());
  if (drawable) {
    const double slotWidth = static_cast<double>(plotRight - plotLeft) / count;
    const int gap = std::max(S(2), static_cast<int>(slotWidth / 5.0));
    const int barWidth = std::max(S(2), static_cast<int>(std::floor(slotWidth)) - gap);
    const int plotHeight = plotBottom - plotTop - S(3);
    for (int i = 0; i < count; ++i) {
      const double value = static_cast<double>(buckets[static_cast<size_t>(i)].tokens);
      if (value <= 0.0) continue;
      const int barHeight = std::max(S(1), static_cast<int>(std::lround(value / high * plotHeight)));
      const int barLeft = plotLeft + static_cast<int>(std::lround(i * slotWidth + (slotWidth - barWidth) / 2.0));
      const int barTop = plotBottom - barHeight;
      FillRectSolid(dc, barLeft, std::max(plotTop, barTop), barLeft + barWidth, plotBottom, kDshGold);
    }
  } else {
    std::wstring message = L"暂无已记录的 Token 消耗";
    if (loading) message = L"正在汇总历史会话的 Token 消耗…";
    else if (unavailable) message = L"当前 DSH 未提供历史会话查询";
    else if (failed) message = L"Token 历史读取失败，稍后会自动重试";
    DrawTextBlock(dc, message, plotLeft + S(8), plotTop, plotRight - plotLeft - S(16), plotBottom - plotTop,
                  g.bodyFont, kColorMuted, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
  }

  if (count > 0) {
    std::vector<int> tickIndices;
    if (count <= 5) {
      for (int i = 0; i < count; ++i) tickIndices.push_back(i);
    } else if (count >= 30) {
      tickIndices = {0, 6, 12, 18, 24, count - 1};
    } else {
      tickIndices = {0, 3, 6, 9, count - 1};
    }
    const double slotWidth = static_cast<double>(plotRight - plotLeft) / count;
    for (const int index : tickIndices) {
      if (index < 0 || index >= count) continue;
      std::wstring label = buckets[static_cast<size_t>(index)].label;
      if (period == kTokenMonth && label.size() >= 7) label = label.substr(2);
      const int center = plotLeft + static_cast<int>(std::lround((index + 0.5) * slotWidth));
      DrawTextBlock(dc, label, center - S(32), height - S(28), S(64), S(18), g.smallFont, kColorMuted,
                    DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
  }
}

void DrawHoverContent(HDC dc, int width, int height) {
  FillRectSolid(dc, 0, 0, width, height, HoverBgColor());
  const int radius = S(18);
  HPEN borderPen = CreatePen(PS_SOLID, std::max(1, S(1)), BorderColor());
  HGDIOBJ oldPen = SelectObject(dc, borderPen);
  HGDIOBJ oldBrush = SelectObject(dc, GetStockObject(NULL_BRUSH));
  RoundRect(dc, 0, 0, width, height, radius, radius);
  SelectObject(dc, oldBrush);
  SelectObject(dc, oldPen);
  DeleteObject(borderPen);

  const MetricId id = static_cast<MetricId>(std::max(0, std::min(kMetricCount - 1, g.hoverMetric)));
  const int left = S(16);
  const int right = width - S(16);
  if (id == kBalance) {
    DrawBalanceHoverContent(dc, width, height, left, right);
    return;
  }
  if (id == kTokenSpeed) {
    DrawTokenUsageHoverContent(dc, width, height, left, right);
    return;
  }
  const double current = MetricValue(id);
  const MetricStats stats = ComputeStats(id);
  DrawTextBlock(dc, MetricTitle(id), left, S(8), width - S(150), S(22), g.titleFont, kColorText,
                DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
  DrawTextBlock(dc, L"最近 60 秒", right - S(100), S(8), S(100), S(22), g.smallFont, kColorMuted,
                DT_RIGHT | DT_VCENTER | DT_SINGLELINE);

  const std::wstring currentText = FormatMetricValue(id, current);
  DrawTextBlock(dc, currentText, left, S(30), S(105), S(29), g.valueFont, ReadableMetricColor(id, current),
                DT_LEFT | DT_VCENTER | DT_SINGLELINE);

  if (stats.count > 0) {
    const std::wstring statsText = L"最低 " + FormatMetricValue(id, stats.minimum) + L"   平均 " +
                                   FormatMetricValue(id, stats.average) + L"   最高 " +
                                   FormatMetricValue(id, stats.maximum);
    DrawTextBlock(dc, statsText, left + S(105), S(34), right - left - S(105), S(22), g.bodyFont, kColorLabel,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
  }

  double low = 0.0;
  double high = 100.0;
  ChartDomain(id, &low, &high);
  const int plotLeft = left + S(38);
  const int plotRight = right;
  const int plotTop = S(70);
  const int plotBottom = height - S(34);
  const COLORREF plotBg = LerpColor(g.bgColor, RGB(0, 0, 0), 0.55);
  FillRectSolid(dc, plotLeft, plotTop, plotRight, plotBottom, plotBg);
  for (int row = 0; row <= 2; ++row) {
    const int y = plotTop + (plotBottom - plotTop) * row / 2;
    FillRectSolid(dc, plotLeft, y, plotRight, y + std::max(1, S(1)), kColorDivider);
    const double axisValue = high - (high - low) * row / 2.0;
    DrawTextBlock(dc, FormatAxisValue(id, axisValue), S(3), y - S(8), plotLeft - S(8), S(16), g.smallFont,
                  kColorMuted, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
  }
  const int middleX = plotLeft + (plotRight - plotLeft) / 2;
  FillRectSolid(dc, middleX, plotTop, middleX + std::max(1, S(1)), plotBottom, kColorDivider);

  if (stats.count == 0) {
    std::wstring message = L"正在收集数据…";
    if (id == kCpuTemp) {
      if (g.authMode == kAuthNone || g.authMode == kAuthDenied) {
        message = L"未授权 · 运行 /sysmon auth 选择授权";
      } else {
        message = L"等待提权传感器返回数据…";
      }
    } else if ((id == kGpuTemp || id == kGpuUse) && !g.metrics.gpuAvailable) {
      message = L"未检测到 NVIDIA GPU / NVML";
    } else if (id == kTokenSpeed) {
      message = g.dsh.available ? L"正在收集吞吐历史…" : L"等待 DSH 数据…";
    }
    DrawTextBlock(dc, message, plotLeft + S(8), plotTop, plotRight - plotLeft - S(16), plotBottom - plotTop,
                  g.bodyFont, kColorMuted, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
  } else {
    const double plotWidth = static_cast<double>(plotRight - plotLeft);
    const double plotHeight = static_cast<double>(plotBottom - plotTop - S(3));
    bool havePrevious = false;
    double previousX = 0.0;
    double previousY = 0.0;
    double previousValue = 0.0;
    double latestX = 0.0;
    double latestY = 0.0;
    for (int k = 0; k < g.historyCount; ++k) {
      const int slot = g.historyCount - 1 - k;
      const double value = g.history[id][slot];
      if (!std::isfinite(value) || value < 0.0) {
        havePrevious = false;
        continue;
      }
      const double x = plotRight - (static_cast<double>(slot) / static_cast<double>(kHistorySamples - 1)) * plotWidth;
      const double normalized = Clamp01((value - low) / (high - low));
      const double y = plotBottom - S(2) - normalized * plotHeight;
      if (havePrevious) {
        COLORREF segmentColor = kDshGold;
        if (id != kTokenSpeed) {
          const double percentA = MetricPercent(id, previousValue);
          const double percentB = MetricPercent(id, value);
          const double percent = percentA < 0.0 ? percentB : percentB < 0.0 ? percentA : (percentA + percentB) / 2.0;
          segmentColor = LightenColor(PercentColor(percent), 0.16);
        }
        HPEN pen = CreatePen(PS_SOLID, std::max(1, S(2)), segmentColor);
        HGDIOBJ oldPen = SelectObject(dc, pen);
        MoveToEx(dc, static_cast<int>(std::lround(previousX)), static_cast<int>(std::lround(previousY)), nullptr);
        LineTo(dc, static_cast<int>(std::lround(x)), static_cast<int>(std::lround(y)));
        SelectObject(dc, oldPen);
        DeleteObject(pen);
      }
      previousX = x;
      previousY = y;
      previousValue = value;
      latestX = x;
      latestY = y;
      havePrevious = true;
    }
    HBRUSH pointBrush = CreateSolidBrush(ReadableMetricColor(id, current));
    HGDIOBJ oldBrush = SelectObject(dc, pointBrush);
    HPEN nullPen = static_cast<HPEN>(GetStockObject(NULL_PEN));
    HGDIOBJ oldPen = SelectObject(dc, nullPen);
    const int pointX = static_cast<int>(std::lround(latestX));
    const int pointY = static_cast<int>(std::lround(latestY));
    Ellipse(dc, pointX - S(3), pointY - S(3), pointX + S(3), pointY + S(3));
    SelectObject(dc, oldPen);
    SelectObject(dc, oldBrush);
    DeleteObject(pointBrush);
  }

  DrawTextBlock(dc, L"60 秒前", plotLeft, height - S(28), S(90), S(18), g.smallFont, kColorMuted,
                DT_LEFT | DT_VCENTER | DT_SINGLELINE);
  DrawTextBlock(dc, L"30 秒前", middleX - S(50), height - S(28), S(100), S(18), g.smallFont, kColorMuted,
                DT_CENTER | DT_VCENTER | DT_SINGLELINE);
  DrawTextBlock(dc, L"现在", plotRight - S(70), height - S(28), S(70), S(18), g.smallFont, kColorMuted,
                DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
}

void ApplyRoundedRegion(HWND window, int width, int height, int radius) {
  HRGN region = CreateRoundRectRgn(0, 0, width + 1, height + 1, radius, radius);
  if (region != nullptr && !SetWindowRgn(window, region, TRUE)) DeleteObject(region);
}

// ---- Window behavior -----------------------------------------------------

void HideHover() {
  if (g.hover != nullptr && g.hoverVisible) ShowWindow(g.hover, SW_HIDE);
  g.hoverVisible = false;
}

void ClampWindowToMonitor(HWND window, int* x, int* y, int width, int height) {
  (void)window;
  RECT rect = {*x, *y, *x + width, *y + height};
  HMONITOR monitor = MonitorFromRect(&rect, MONITOR_DEFAULTTONEAREST);
  MONITORINFO info = {};
  info.cbSize = sizeof(info);
  if (monitor != nullptr && GetMonitorInfoW(monitor, &info)) {
    const RECT& work = info.rcWork;
    if (*x + width > work.right) *x = work.right - width;
    if (*y + height > work.bottom) *y = work.bottom - height;
    if (*x < work.left) *x = work.left;
    if (*y < work.top) *y = work.top;
  }
}

void PositionHover() {
  if (g.window == nullptr || g.hover == nullptr) return;
  RECT rect = {};
  GetWindowRect(g.window, &rect);
  const int width = S(kBaseHoverWidth);
  const int height = S(kBaseHoverHeight);
  const int cellWidth = S(104);
  const int hovered = std::max(0, std::min(kMetricCount - 1, g.hoverMetric));
  int x = rect.left + cellWidth * hovered + cellWidth / 2 - width / 2;
  if (x < rect.left) x = rect.left;
  int y = rect.bottom + S(7);
  HMONITOR monitor = MonitorFromRect(&rect, MONITOR_DEFAULTTONEAREST);
  MONITORINFO info = {};
  info.cbSize = sizeof(info);
  if (monitor != nullptr && GetMonitorInfoW(monitor, &info)) {
    const RECT& work = info.rcWork;
    if (y + height > work.bottom) y = rect.top - height - S(7);
    if (x + width > work.right) x = work.right - width - S(6);
    if (x < work.left) x = work.left;
    if (y < work.top) y = work.top;
  }
  SetWindowPos(g.hover, HWND_TOPMOST, x, y, width, height, SWP_NOACTIVATE | SWP_SHOWWINDOW);
  ApplyRoundedRegion(g.hover, width, height, S(18));
}

void ShowHover() {
  if (g.window == nullptr || g.hover == nullptr) return;
  if (!IsWindowVisible(g.window)) return;
  PositionHover();
  g.hoverVisible = true;
  InvalidateRect(g.hover, nullptr, FALSE);
}

void ShowWidget() {
  if (g.window == nullptr) return;
  ShowWindow(g.window, SW_SHOWNOACTIVATE);
  SetWindowPos(g.window, g.topmost ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0,
               SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
  RefreshMetrics();
  InvalidateRect(g.window, nullptr, FALSE);
  UpdateWindow(g.window);
}

void ApplyAuthorizationChoice(int choice) {
  const int previous = g.authMode;
  if (choice == kAuthButtonTemporary) {
    SignalSensorStop();
    Sleep(300);
    ResetSensorStopEvent();
    if (!RunHelperElevated(L"--temp", false, nullptr)) {
      MessageBoxW(g.window,
                  L"未获得管理员授权，CPU 温度仍显示为未授权。\n其他指标不受影响，可稍后右键选择「CPU 温度授权」。",
                  L"系统监视器", MB_OK | MB_ICONWARNING);
      return;
    }
    g.authMode = kAuthTemporary;
    DeleteStringValue(L"AuthMode");
  } else if (choice == kAuthButtonPermanent) {
    SignalSensorStop();
    if (previous == kAuthTemporary) Sleep(1200);
    DWORD exitCode = 1;
    if (!RunHelperElevated(L"--install-task", true, &exitCode) || exitCode != 0) {
      MessageBoxW(g.window, L"未能创建按需传感器计划任务（可能取消了 UAC）。CPU 温度仍显示为未授权。",
                  L"系统监视器", MB_OK | MB_ICONWARNING);
      return;
    }
    if (!StartScheduledSensor()) {
      MessageBoxW(g.window, L"计划任务已创建，但本次启动传感器失败。可稍后在右键菜单重新授权。",
                  L"系统监视器", MB_OK | MB_ICONWARNING);
      return;
    }
    g.authMode = kAuthPermanent;
    WriteString(L"AuthMode", L"permanent");
  } else if (choice == kAuthButtonDeny) {
    if (previous == kAuthPermanent) {
      DWORD exitCode = 1;
      if (!RunHelperElevated(L"--uninstall-task", true, &exitCode) || exitCode != 0) {
        MessageBoxW(g.window, L"无法撤销永久授权（可能取消了 UAC）。CPU 温度保持当前已授权状态。",
                    L"系统监视器", MB_OK | MB_ICONWARNING);
        return;
      }
    }
    SignalSensorStop();
    g.authMode = kAuthDenied;
    WriteString(L"AuthMode", L"denied");
  } else {
    return;
  }
  g.forceAuthPrompt = false;
  g.historyCount = 0;
  g.lastGoodCpuTemp = -1.0;
  g.lastGoodCpuTempAt = 0;
  g.lastSensorRestartAttempt = NowUnixMs();
  RefreshMetrics();
  InvalidateRect(g.window, nullptr, FALSE);
  if (g.hoverVisible) InvalidateRect(g.hover, nullptr, FALSE);
}

void LayoutAuthButtons(int width) {
  const int margin = S(22);
  const int buttonHeight = S(58);
  const int gap = S(8);
  const int start = S(146);
  for (int i = 0; i < 3; ++i) {
    const int top = start + i * (buttonHeight + gap);
    g.authButtons[i] = {margin, top, width - margin, top + buttonHeight};
  }
}

void DrawAuthContent(HDC dc, int width, int height) {
  FillRectSolid(dc, 0, 0, width, height, kColorBg);
  HPEN borderPen = CreatePen(PS_SOLID, std::max(1, S(1)), kColorBorder);
  HGDIOBJ oldPen = SelectObject(dc, borderPen);
  HGDIOBJ oldBrush = SelectObject(dc, GetStockObject(NULL_BRUSH));
  RoundRect(dc, 0, 0, width, height, S(20), S(20));
  SelectObject(dc, oldBrush);
  SelectObject(dc, oldPen);
  DeleteObject(borderPen);

  const int left = S(24);
  const int right = width - S(24);
  DrawTextBlock(dc, L"CPU 温度授权", left, S(16), right - left - S(30), S(30), g.authTitleFont, kColorText,
                DT_LEFT | DT_VCENTER | DT_SINGLELINE);
  DrawTextBlock(dc, L"×", right - S(28), S(14), S(28), S(30), g.titleFont, kColorMuted,
                DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
  DrawTextBlock(dc, L"是否允许读取真实 CPU 封装温度？", left, S(50), right - left, S(22), g.titleFont, kColorText,
                DT_LEFT | DT_VCENTER | DT_SINGLELINE);
  DrawTextBlock(dc,
                L"需要临时管理员权限启动只读传感器 helper。\n"
                L"它只读取 CPU 温度，不写入硬件、不联网；退出监视器后 helper 自动退出。\n"
                L"可随时在右键菜单或 /sysmon auth 中更改授权方式。",
                left, S(78), right - left, S(58), g.bodyFont, kColorLabel,
                DT_LEFT | DT_TOP | DT_WORDBREAK | DT_EDITCONTROL);

  LayoutAuthButtons(width);
  const wchar_t* titles[3] = {L"临时授权", L"永久授权", L"拒绝"};
  const wchar_t* descriptions[3] = {
      L"仅本次运行有效；退出或重启后失效，下次会再次询问",
      L"首次一次 UAC；注册当前用户按需计划任务，以后不再询问",
      L"不加载传感器驱动；CPU 温度显示未授权，其他指标照常",
  };
  const COLORREF accents[3] = {kGradientGreen, kGradientAmber, kColorMuted};

  for (int i = 0; i < 3; ++i) {
    const RECT& rect = g.authButtons[i];
    const bool hovered = g.authHover == i;
    const COLORREF fill = hovered ? RGB(23, 37, 62) : RGB(15, 23, 42);
    const COLORREF border = hovered ? LightenColor(accents[i], 0.2) : kColorBorder;
    HBRUSH brush = CreateSolidBrush(fill);
    HPEN pen = CreatePen(PS_SOLID, std::max(1, S(1)), border);
    HGDIOBJ oldPen2 = SelectObject(dc, pen);
    HGDIOBJ oldBrush2 = SelectObject(dc, brush);
    RoundRect(dc, rect.left, rect.top, rect.right, rect.bottom, S(10), S(10));
    SelectObject(dc, oldBrush2);
    SelectObject(dc, oldPen2);
    DeleteObject(brush);
    DeleteObject(pen);
    FillRectSolid(dc, rect.left + S(12), rect.top + S(10), rect.left + S(16), rect.bottom - S(10), accents[i]);
    const int textLeft = rect.left + S(28);
    const int textWidth = rect.right - textLeft - S(12);
    DrawTextBlock(dc, titles[i], textLeft, rect.top + S(7), textWidth, S(22), g.authButtonFont, kColorText,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    DrawTextBlock(dc, descriptions[i], textLeft, rect.top + S(28), textWidth, S(21), g.smallFont, kColorLabel,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
  }
  DrawTextBlock(dc, L"按 1 / 2 / 3 选择   ·   Esc 关闭", left, height - S(27), right - left, S(18), g.smallFont,
                kColorMuted, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
}

LRESULT CALLBACK AuthWndProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
  switch (message) {
    case WM_ERASEBKGND:
      return 1;
    case WM_PAINT: {
      PAINTSTRUCT paint = {};
      HDC dc = BeginPaint(window, &paint);
      RECT rect = {};
      GetClientRect(window, &rect);
      const int width = rect.right - rect.left;
      const int height = rect.bottom - rect.top;
      if (EnsureBuffer(g.authBack, window, width, height)) {
        DrawAuthContent(g.authBack.dc, width, height);
        BitBlt(dc, 0, 0, width, height, g.authBack.dc, 0, 0, SRCCOPY);
      }
      EndPaint(window, &paint);
      return 0;
    }
    case WM_MOUSEMOVE: {
      TRACKMOUSEEVENT tracking = {};
      tracking.cbSize = sizeof(tracking);
      tracking.dwFlags = TME_LEAVE;
      tracking.hwndTrack = window;
      TrackMouseEvent(&tracking);
      POINT point = {static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam))};
      int hovered = -1;
      for (int i = 0; i < 3; ++i) {
        if (PtInRect(&g.authButtons[i], point)) {
          hovered = i;
          break;
        }
      }
      if (hovered != g.authHover) {
        g.authHover = hovered;
        InvalidateRect(window, nullptr, FALSE);
      }
      return 0;
    }
    case WM_MOUSELEAVE:
      if (g.authHover != -1) {
        g.authHover = -1;
        InvalidateRect(window, nullptr, FALSE);
      }
      return 0;
    case WM_LBUTTONUP: {
      POINT point = {static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam))};
      for (int i = 0; i < 3; ++i) {
        if (PtInRect(&g.authButtons[i], point)) {
          g.authDialogResult = i == 0 ? kAuthButtonTemporary : i == 1 ? kAuthButtonPermanent : kAuthButtonDeny;
          DestroyWindow(window);
          return 0;
        }
      }
      if (point.x >= static_cast<LONG>(g.authButtons[0].right - S(28)) && point.y <= S(44)) {
        DestroyWindow(window);
        return 0;
      }
      return 0;
    }
    case WM_KEYDOWN:
      if (wParam == VK_ESCAPE) {
        DestroyWindow(window);
        return 0;
      }
      if (wParam == '1' || wParam == VK_NUMPAD1) {
        g.authDialogResult = kAuthButtonTemporary;
        DestroyWindow(window);
        return 0;
      }
      if (wParam == '2' || wParam == VK_NUMPAD2) {
        g.authDialogResult = kAuthButtonPermanent;
        DestroyWindow(window);
        return 0;
      }
      if (wParam == '3' || wParam == VK_NUMPAD3) {
        g.authDialogResult = kAuthButtonDeny;
        DestroyWindow(window);
        return 0;
      }
      break;
    case WM_CLOSE:
      DestroyWindow(window);
      return 0;
    case WM_DESTROY:
      ReleaseBuffer(g.authBack);
      g.authDialog = nullptr;
      return 0;
  }
  return DefWindowProcW(window, message, wParam, lParam);
}

void PromptForAuthorization() {
  if (g.window == nullptr || g.authPromptActive) return;
  if (!IsWindowVisible(g.window)) ShowWidget();
  g.authPromptActive = true;
  g.authDialogResult = 0;
  g.authHover = -1;

  const int width = S(kBaseAuthWidth);
  const int height = S(kBaseAuthHeight);
  int x = S(100);
  int y = S(100);
  RECT workArea = {};
  if (SystemParametersInfoW(SPI_GETWORKAREA, 0, &workArea, 0)) {
    x = workArea.left + ((workArea.right - workArea.left) - width) / 2;
    y = workArea.top + ((workArea.bottom - workArea.top) - height) / 2;
  }
  HWND dialog = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST, kAuthClass, L"系统监视器 · CPU 温度授权",
                                WS_POPUP, x, y, width, height, g.window, nullptr, g.instance, nullptr);
  if (dialog == nullptr) {
    g.authPromptActive = false;
    return;
  }
  g.authDialog = dialog;
  ApplyRoundedRegion(dialog, width, height, S(20));
  EnableWindow(g.window, FALSE);
  ShowWindow(dialog, SW_SHOW);
  SetForegroundWindow(dialog);
  SetFocus(dialog);

  MSG message = {};
  while (g.authDialog != nullptr && GetMessageW(&message, nullptr, 0, 0) > 0) {
    if (message.message == WM_QUIT) {
      PostQuitMessage(static_cast<int>(message.wParam));
      break;
    }
    TranslateMessage(&message);
    DispatchMessageW(&message);
  }
  if (g.authDialog != nullptr) DestroyWindow(g.authDialog);
  if (g.window != nullptr) EnableWindow(g.window, TRUE);
  const int choice = g.authDialogResult;
  g.authPromptActive = false;
  if (choice != 0) ApplyAuthorizationChoice(choice);
}

// ---- Appearance -----------------------------------------------------------

const int kAppearanceHoverOpacity = 10;
const int kAppearanceHoverSize = 11;
const int kAppearanceHoverReset = 20;
const int kAppearanceHoverDone = 21;
const int kAppearanceHoverClose = 22;

void ApplyLayeredAppearance() {
  const int clamped = std::max(kMinOpacity, std::min(kMaxOpacity, g.opacityPercent));
  const BYTE alpha = static_cast<BYTE>(std::lround(clamped * 255.0 / 100.0));
  if (g.window != nullptr) SetLayeredWindowAttributes(g.window, 0, alpha, LWA_ALPHA);
  if (g.hover != nullptr) SetLayeredWindowAttributes(g.hover, 0, alpha, LWA_ALPHA);
}

void ApplyWidgetSize() {
  CreateFonts();
  if (g.window != nullptr) {
    RECT rect = {};
    GetWindowRect(g.window, &rect);
    const int oldWidth = rect.right - rect.left;
    const int oldHeight = rect.bottom - rect.top;
    const int width = S(kBaseWidth);
    const int height = S(kBaseHeight);
    int x = rect.left + (oldWidth - width) / 2;
    int y = rect.top + (oldHeight - height) / 2;
    ClampWindowToMonitor(g.window, &x, &y, width, height);
    SetWindowPos(g.window, nullptr, x, y, width, height, SWP_NOZORDER | SWP_NOACTIVATE);
    ApplyRoundedRegion(g.window, width, height, S(20));
    g.hasSavedPosition = true;
    g.savedX = x;
    g.savedY = y;
    SaveWindowPosition(x, y);
    g.historyCount = 0;
    InvalidateRect(g.window, nullptr, FALSE);
  }
  if (g.hover != nullptr) {
    if (g.hoverVisible) {
      PositionHover();
    } else {
      const int hoverWidth = S(kBaseHoverWidth);
      const int hoverHeight = S(kBaseHoverHeight);
      SetWindowPos(g.hover, nullptr, 0, 0, hoverWidth, hoverHeight, SWP_NOZORDER | SWP_NOACTIVATE);
      ApplyRoundedRegion(g.hover, hoverWidth, hoverHeight, S(18));
    }
    InvalidateRect(g.hover, nullptr, FALSE);
  }
}

void ApplyBackgroundAppearance() {
  if (g.window != nullptr) InvalidateRect(g.window, nullptr, FALSE);
  if (g.hover != nullptr && g.hoverVisible) InvalidateRect(g.hover, nullptr, FALSE);
  if (g.appearanceDialog != nullptr) InvalidateRect(g.appearanceDialog, nullptr, FALSE);
}

void SetOpacityPercent(int value) {
  value = std::max(kMinOpacity, std::min(kMaxOpacity, value));
  value = ((value + 2) / 5) * 5;
  value = std::max(kMinOpacity, std::min(kMaxOpacity, value));
  if (value == g.opacityPercent) return;
  g.opacityPercent = value;
  WriteDword(L"Opacity", static_cast<DWORD>(value));
  ApplyLayeredAppearance();
  if (g.appearanceDialog != nullptr) InvalidateRect(g.appearanceDialog, nullptr, FALSE);
}

void SetSizePercent(int value) {
  value = std::max(kMinSizePercent, std::min(kMaxSizePercent, value));
  value = ((value + 2) / 5) * 5;
  value = std::max(kMinSizePercent, std::min(kMaxSizePercent, value));
  if (value == g.sizePercent) return;
  g.sizePercent = value;
  WriteDword(L"SizePercent", static_cast<DWORD>(value));
  ApplyWidgetSize();
  if (g.appearanceDialog != nullptr) InvalidateRect(g.appearanceDialog, nullptr, FALSE);
}

void SetBackgroundColor(COLORREF color) {
  if (color == g.bgColor) return;
  g.bgColor = color;
  WriteDword(L"BgColor", static_cast<DWORD>(color));
  ApplyBackgroundAppearance();
}

void LayoutAppearanceControls(int width, int height) {
  const int right = width - U(24);
  g.appearanceCloseButton = {right - U(30), U(12), right, U(44)};
  g.appearanceOpacityTrack = {U(156), U(94), width - U(122), U(102)};
  g.appearanceSizeTrack = {U(156), U(160), width - U(122), U(168)};
  const int swatchSize = U(42);
  const int gap = U(14);
  const int total = kBgPaletteCount * swatchSize + (kBgPaletteCount - 1) * gap;
  const int start = (width - total) / 2;
  const int top = U(244);
  for (int i = 0; i < kBgPaletteCount; ++i) {
    const int x = start + i * (swatchSize + gap);
    g.appearanceSwatches[i] = {x, top, x + swatchSize, top + swatchSize};
  }
  g.appearanceResetButton = {U(24), height - U(72), U(150), height - U(30)};
  g.appearanceDoneButton = {width - U(150), height - U(72), width - U(24), height - U(30)};
}

void DrawAppearanceSlider(HDC dc, const RECT& track, int percent, int minimum, int maximum) {
  const int radius = std::max(1, static_cast<int>((track.bottom - track.top) / 2));
  HBRUSH background = CreateSolidBrush(RGB(30, 41, 59));
  HGDIOBJ oldBrush = SelectObject(dc, background);
  HGDIOBJ oldPen = SelectObject(dc, GetStockObject(NULL_PEN));
  RoundRect(dc, track.left, track.top, track.right, track.bottom, radius * 2, radius * 2);
  const double fraction = static_cast<double>(percent - minimum) / static_cast<double>(maximum - minimum);
  const int knobX = track.left + static_cast<int>(std::lround(fraction * (track.right - track.left)));
  const int midY = (track.top + track.bottom) / 2;
  const int knobRadius = U(8);
  HBRUSH filled = CreateSolidBrush(kDshGold);
  SelectObject(dc, filled);
  if (knobX > track.left) RoundRect(dc, track.left, track.top, knobX, track.bottom, radius * 2, radius * 2);
  SelectObject(dc, filled);
  Ellipse(dc, knobX - knobRadius, midY - knobRadius, knobX + knobRadius, midY + knobRadius);
  SelectObject(dc, oldPen);
  SelectObject(dc, oldBrush);
  DeleteObject(background);
  DeleteObject(filled);
}

void DrawAppearanceContent(HDC dc, int width, int height) {
  FillRectSolid(dc, 0, 0, width, height, g.bgColor);
  HPEN borderPen = CreatePen(PS_SOLID, std::max(1, U(1)), BorderColor());
  HGDIOBJ oldPen = SelectObject(dc, borderPen);
  HGDIOBJ oldBrush = SelectObject(dc, GetStockObject(NULL_BRUSH));
  RoundRect(dc, 0, 0, width, height, U(20), U(20));
  SelectObject(dc, oldBrush);
  SelectObject(dc, oldPen);
  DeleteObject(borderPen);

  const int left = U(24);
  const int right = width - U(24);
  DrawTextBlock(dc, L"外观设置", left, U(14), U(260), U(34), g.fixedTitleFont, kColorText,
                DT_LEFT | DT_VCENTER | DT_SINGLELINE);
  DrawTextBlock(dc, L"×", g.appearanceCloseButton.left, U(12), U(30), U(30), g.fixedTitleFont,
                g.appearanceHover == kAppearanceHoverClose ? kColorText : kColorMuted,
                DT_CENTER | DT_VCENTER | DT_SINGLELINE);
  DrawTextBlock(dc, L"拖动滑块即时预览；设置写入当前用户并自动保存。", left, U(50), right - left, U(22),
                g.fixedSmallFont, kColorLabel, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

  DrawTextBlock(dc, L"透明度", left, U(82), U(110), U(28), g.fixedBodyFont, kColorText,
                DT_LEFT | DT_VCENTER | DT_SINGLELINE);
  DrawTextBlock(dc, std::to_wstring(g.opacityPercent) + L"%", width - U(112), U(80), U(92), U(30),
                g.fixedValueFont, kDshGold, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
  DrawAppearanceSlider(dc, g.appearanceOpacityTrack, g.opacityPercent, kMinOpacity, kMaxOpacity);
  DrawTextBlock(dc, L"40%", g.appearanceOpacityTrack.left, U(106), U(60), U(18), g.fixedSmallFont, kColorMuted,
                DT_LEFT | DT_VCENTER | DT_SINGLELINE);
  DrawTextBlock(dc, L"100%", g.appearanceOpacityTrack.right - U(60), U(106), U(60), U(18), g.fixedSmallFont,
                kColorMuted, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);

  DrawTextBlock(dc, L"大小", left, U(148), U(110), U(28), g.fixedBodyFont, kColorText,
                DT_LEFT | DT_VCENTER | DT_SINGLELINE);
  DrawTextBlock(dc, std::to_wstring(g.sizePercent) + L"%", width - U(112), U(146), U(92), U(30),
                g.fixedValueFont, kDshGold, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
  DrawAppearanceSlider(dc, g.appearanceSizeTrack, g.sizePercent, kMinSizePercent, kMaxSizePercent);
  DrawTextBlock(dc, L"70%", g.appearanceSizeTrack.left, U(172), U(60), U(18), g.fixedSmallFont, kColorMuted,
                DT_LEFT | DT_VCENTER | DT_SINGLELINE);
  DrawTextBlock(dc, L"150%", g.appearanceSizeTrack.right - U(60), U(172), U(60), U(18), g.fixedSmallFont,
                kColorMuted, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);

  const wchar_t* paletteNames[] = {L"深蓝", L"午夜黑", L"石墨灰", L"墨绿", L"暗紫", L"藏青", L"酒红", L"深棕"};
  int selectedPalette = -1;
  for (int i = 0; i < kBgPaletteCount; ++i) {
    if (kBgPalette[i] == g.bgColor) selectedPalette = i;
  }
  const std::wstring backgroundText = std::wstring(L"背景色 · ") +
      (selectedPalette >= 0 ? paletteNames[selectedPalette] : L"自定义");
  DrawTextBlock(dc, backgroundText, left, U(210), U(300), U(28), g.fixedBodyFont, kColorText,
                DT_LEFT | DT_VCENTER | DT_SINGLELINE);
  for (int i = 0; i < kBgPaletteCount; ++i) {
    const RECT& swatch = g.appearanceSwatches[i];
    const bool selected = i == selectedPalette;
    const bool hovered = g.appearanceHover == i;
    const COLORREF border = selected ? kDshGold : hovered ? kColorText : BorderColor();
    const int penWidth = std::max(1, U(selected ? 3 : 1));
    HBRUSH brush = CreateSolidBrush(kBgPalette[i]);
    HPEN pen = CreatePen(PS_SOLID, penWidth, border);
    HGDIOBJ oldB = SelectObject(dc, brush);
    HGDIOBJ oldP = SelectObject(dc, pen);
    RoundRect(dc, swatch.left, swatch.top, swatch.right, swatch.bottom, U(9), U(9));
    SelectObject(dc, oldP);
    SelectObject(dc, oldB);
    DeleteObject(brush);
    DeleteObject(pen);
  }

  const bool resetHovered = g.appearanceHover == kAppearanceHoverReset;
  const bool doneHovered = g.appearanceHover == kAppearanceHoverDone;
  HBRUSH resetBrush = CreateSolidBrush(resetHovered ? LightenColor(g.bgColor, 0.10) : g.bgColor);
  HPEN resetPen = CreatePen(PS_SOLID, std::max(1, U(1)), resetHovered ? kColorText : BorderColor());
  HGDIOBJ oldB1 = SelectObject(dc, resetBrush);
  HGDIOBJ oldP1 = SelectObject(dc, resetPen);
  RoundRect(dc, g.appearanceResetButton.left, g.appearanceResetButton.top, g.appearanceResetButton.right,
            g.appearanceResetButton.bottom, U(11), U(11));
  SelectObject(dc, oldP1);
  SelectObject(dc, oldB1);
  DeleteObject(resetBrush);
  DeleteObject(resetPen);
  DrawTextBlock(dc, L"恢复默认", g.appearanceResetButton.left, g.appearanceResetButton.top,
                g.appearanceResetButton.right - g.appearanceResetButton.left,
                g.appearanceResetButton.bottom - g.appearanceResetButton.top, g.fixedButtonFont, kColorText,
                DT_CENTER | DT_VCENTER | DT_SINGLELINE);

  HBRUSH doneBrush = CreateSolidBrush(doneHovered ? LightenColor(kDshGold, 0.18) : kDshGold);
  HPEN donePen = CreatePen(PS_SOLID, std::max(1, U(1)), kDshGold);
  HGDIOBJ oldB2 = SelectObject(dc, doneBrush);
  HGDIOBJ oldP2 = SelectObject(dc, donePen);
  RoundRect(dc, g.appearanceDoneButton.left, g.appearanceDoneButton.top, g.appearanceDoneButton.right,
            g.appearanceDoneButton.bottom, U(11), U(11));
  SelectObject(dc, oldP2);
  SelectObject(dc, oldB2);
  DeleteObject(doneBrush);
  DeleteObject(donePen);
  DrawTextBlock(dc, L"完成", g.appearanceDoneButton.left, g.appearanceDoneButton.top,
                g.appearanceDoneButton.right - g.appearanceDoneButton.left,
                g.appearanceDoneButton.bottom - g.appearanceDoneButton.top, g.fixedButtonFont, RGB(15, 23, 42),
                DT_CENTER | DT_VCENTER | DT_SINGLELINE);
  DrawTextBlock(dc, L"Esc 关闭；拖动时实时生效。", left, height - U(24), right - left, U(18), g.fixedSmallFont,
                kColorMuted, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
}

void UpdateAppearanceSliderFromX(int slider, int x) {
  if (slider == 0) {
    const RECT& track = g.appearanceOpacityTrack;
    const double fraction = std::max(0.0, std::min(1.0, static_cast<double>(x - track.left) /
                                                                 static_cast<double>(std::max(1, static_cast<int>(track.right - track.left)))));
    SetOpacityPercent(kMinOpacity + static_cast<int>(std::lround(fraction * (kMaxOpacity - kMinOpacity))));
  } else if (slider == 1) {
    const RECT& track = g.appearanceSizeTrack;
    const double fraction = std::max(0.0, std::min(1.0, static_cast<double>(x - track.left) /
                                                                 static_cast<double>(std::max(1, static_cast<int>(track.right - track.left)))));
    SetSizePercent(kMinSizePercent + static_cast<int>(std::lround(fraction * (kMaxSizePercent - kMinSizePercent))));
  }
  if (g.appearanceDialog != nullptr) InvalidateRect(g.appearanceDialog, nullptr, FALSE);
}

void ResetAppearanceSettings() {
  g.opacityPercent = kDefaultOpacity;
  g.sizePercent = kDefaultSizePercent;
  g.bgColor = kDefaultBgColor;
  WriteDword(L"Opacity", static_cast<DWORD>(g.opacityPercent));
  WriteDword(L"SizePercent", static_cast<DWORD>(g.sizePercent));
  WriteDword(L"BgColor", static_cast<DWORD>(g.bgColor));
  ApplyWidgetSize();
  ApplyLayeredAppearance();
  ApplyBackgroundAppearance();
}

LRESULT CALLBACK AppearanceWndProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
  switch (message) {
    case WM_ERASEBKGND:
      return 1;
    case WM_PAINT: {
      PAINTSTRUCT paint = {};
      HDC dc = BeginPaint(window, &paint);
      RECT rect = {};
      GetClientRect(window, &rect);
      const int width = rect.right - rect.left;
      const int height = rect.bottom - rect.top;
      if (EnsureBuffer(g.appearanceBack, window, width, height)) {
        DrawAppearanceContent(g.appearanceBack.dc, width, height);
        BitBlt(dc, 0, 0, width, height, g.appearanceBack.dc, 0, 0, SRCCOPY);
      }
      EndPaint(window, &paint);
      return 0;
    }
    case WM_MOUSEMOVE: {
      TRACKMOUSEEVENT tracking = {};
      tracking.cbSize = sizeof(tracking);
      tracking.dwFlags = TME_LEAVE;
      tracking.hwndTrack = window;
      TrackMouseEvent(&tracking);
      const POINT point = {static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam))};
      if (g.appearanceDrag >= 0) {
        UpdateAppearanceSliderFromX(g.appearanceDrag, point.x);
        return 0;
      }
      int hovered = -1;
      if (PtInRect(&g.appearanceOpacityTrack, point)) hovered = kAppearanceHoverOpacity;
      else if (PtInRect(&g.appearanceSizeTrack, point)) hovered = kAppearanceHoverSize;
      else {
        for (int i = 0; i < kBgPaletteCount; ++i) {
          if (PtInRect(&g.appearanceSwatches[i], point)) {
            hovered = i;
            break;
          }
        }
      }
      if (hovered == -1 && PtInRect(&g.appearanceCloseButton, point)) hovered = kAppearanceHoverClose;
      else if (hovered == -1 && PtInRect(&g.appearanceResetButton, point)) hovered = kAppearanceHoverReset;
      else if (hovered == -1 && PtInRect(&g.appearanceDoneButton, point)) hovered = kAppearanceHoverDone;
      if (hovered != g.appearanceHover) {
        g.appearanceHover = hovered;
        InvalidateRect(window, nullptr, FALSE);
      }
      return 0;
    }
    case WM_LBUTTONDOWN: {
      const POINT point = {static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam))};
      if (PtInRect(&g.appearanceOpacityTrack, point)) {
        g.appearanceDrag = 0;
        SetCapture(window);
        UpdateAppearanceSliderFromX(0, point.x);
      } else if (PtInRect(&g.appearanceSizeTrack, point)) {
        g.appearanceDrag = 1;
        SetCapture(window);
        UpdateAppearanceSliderFromX(1, point.x);
      } else {
        bool handled = false;
        for (int i = 0; i < kBgPaletteCount; ++i) {
          if (PtInRect(&g.appearanceSwatches[i], point)) {
            SetBackgroundColor(kBgPalette[i]);
            handled = true;
            break;
          }
        }
        if (!handled && PtInRect(&g.appearanceResetButton, point)) {
          ResetAppearanceSettings();
        } else if (!handled && (PtInRect(&g.appearanceDoneButton, point) || PtInRect(&g.appearanceCloseButton, point))) {
          DestroyWindow(window);
          return 0;
        }
      }
      return 0;
    }
    case WM_LBUTTONUP:
      if (g.appearanceDrag >= 0) {
        g.appearanceDrag = -1;
        ReleaseCapture();
      }
      return 0;
    case WM_CAPTURECHANGED:
      g.appearanceDrag = -1;
      return 0;
    case WM_MOUSELEAVE:
      if (g.appearanceHover != -1) {
        g.appearanceHover = -1;
        InvalidateRect(window, nullptr, FALSE);
      }
      return 0;
    case WM_KEYDOWN:
      if (wParam == VK_ESCAPE) {
        DestroyWindow(window);
        return 0;
      }
      break;
    case WM_CLOSE:
      DestroyWindow(window);
      return 0;
    case WM_DESTROY:
      ReleaseBuffer(g.appearanceBack);
      g.appearanceDialog = nullptr;
      g.appearanceDrag = -1;
      return 0;
  }
  return DefWindowProcW(window, message, wParam, lParam);
}

void PromptForAppearance() {
  if (g.window == nullptr || g.appearancePromptActive) return;
  if (!IsWindowVisible(g.window)) ShowWidget();
  g.appearancePromptActive = true;
  g.appearanceHover = -1;
  g.appearanceDrag = -1;
  const int width = U(kBaseAppearanceWidth);
  const int height = U(kBaseAppearanceHeight);
  int x = U(100);
  int y = U(100);
  RECT workArea = {};
  if (SystemParametersInfoW(SPI_GETWORKAREA, 0, &workArea, 0)) {
    x = workArea.left + ((workArea.right - workArea.left) - width) / 2;
    y = workArea.top + ((workArea.bottom - workArea.top) - height) / 2;
  }
  HWND dialog = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST, kAppearanceClass, L"系统监视器 · 外观设置",
                                WS_POPUP, x, y, width, height, g.window, nullptr, g.instance, nullptr);
  if (dialog == nullptr) {
    g.appearancePromptActive = false;
    return;
  }
  g.appearanceDialog = dialog;
  LayoutAppearanceControls(width, height);
  ApplyRoundedRegion(dialog, width, height, U(20));
  EnableWindow(g.window, FALSE);
  ShowWindow(dialog, SW_SHOW);
  SetForegroundWindow(dialog);
  SetFocus(dialog);
  MSG message = {};
  while (g.appearanceDialog != nullptr && GetMessageW(&message, nullptr, 0, 0) > 0) {
    if (message.message == WM_QUIT) {
      PostQuitMessage(static_cast<int>(message.wParam));
      break;
    }
    TranslateMessage(&message);
    DispatchMessageW(&message);
  }
  if (g.appearanceDialog != nullptr) DestroyWindow(g.appearanceDialog);
  if (g.window != nullptr) EnableWindow(g.window, TRUE);
  g.appearancePromptActive = false;
}

void HideWidget() {
  if (g.window == nullptr) return;
  HideHover();
  ShowWindow(g.window, SW_HIDE);
}

void ToggleWidget() {
  if (g.window == nullptr) return;
  if (IsWindowVisible(g.window)) {
    HideWidget();
  } else {
    ShowWidget();
  }
}

void ExecuteMenuCommand(UINT command) {
  switch (command) {
    case kMenuToggle:
      ToggleWidget();
      break;
    case kMenuTopmost:
      g.topmost = !g.topmost;
      WriteDword(L"Topmost", g.topmost ? 1 : 0);
      SetWindowPos(g.window, g.topmost ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0,
                   SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
      break;
    case kMenuAutoStart:
      if (SetAutoStart(!g.autoStart)) {
        g.autoStart = !g.autoStart;
      } else {
        MessageBoxW(g.window, L"无法更新开机启动设置，请检查当前用户注册表权限。", L"系统监视器",
                    MB_OK | MB_ICONWARNING | MB_NOFOCUS);
      }
      break;
    case kMenuAuth:
      PromptForAuthorization();
      break;
    case kMenuAppearance:
      PromptForAppearance();
      break;
    case kMenuTokenDay:
    case kMenuTokenMonth:
    case kMenuTokenYear: {
      g.tokenPeriod = command == kMenuTokenDay ? kTokenDay : command == kMenuTokenMonth ? kTokenMonth : kTokenYear;
      WriteDword(L"TokenPeriod", static_cast<DWORD>(g.tokenPeriod));
      if (g.hoverVisible) InvalidateRect(g.hover, nullptr, FALSE);
      break;
    }
    case kMenuExit:
      PostMessageW(g.window, WM_CLOSE, 0, 0);
      break;
  }
}

void ShowContextMenu() {
  HideHover();
  HMENU menu = CreatePopupMenu();
  if (menu == nullptr) return;
  const bool visible = IsWindowVisible(g.window) != FALSE;
  AppendMenuW(menu, MF_STRING | (visible ? MF_CHECKED : 0), kMenuToggle,
              visible ? L"隐藏监视器  Ctrl+Alt+M" : L"显示监视器  Ctrl+Alt+M");
  AppendMenuW(menu, MF_STRING | (g.topmost ? MF_CHECKED : 0), kMenuTopmost, L"始终置顶");
  AppendMenuW(menu, MF_STRING | (g.autoStart ? MF_CHECKED : 0), kMenuAutoStart, L"开机自动启动");
  AppendMenuW(menu, MF_STRING, kMenuAppearance, L"外观设置…");
  HMENU tokenMenu = CreatePopupMenu();
  if (tokenMenu != nullptr) {
    AppendMenuW(tokenMenu, MF_STRING | (g.tokenPeriod == kTokenDay ? MF_CHECKED : 0), kMenuTokenDay,
                L"按日（最近 30 天）");
    AppendMenuW(tokenMenu, MF_STRING | (g.tokenPeriod == kTokenMonth ? MF_CHECKED : 0), kMenuTokenMonth,
                L"按月（最近 12 个月）");
    AppendMenuW(tokenMenu, MF_STRING | (g.tokenPeriod == kTokenYear ? MF_CHECKED : 0), kMenuTokenYear,
                L"按年（最近 5 年）");
    AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(tokenMenu), L"Token 统计");
  }
  AppendMenuW(menu, MF_STRING, kMenuAuth, L"CPU 温度授权…");
  AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
  AppendMenuW(menu, MF_STRING, kMenuExit, L"退出");
  POINT cursor = {};
  GetCursorPos(&cursor);
  SetForegroundWindow(g.window);
  const UINT command = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_NONOTIFY, cursor.x, cursor.y, 0,
                                      g.window, nullptr);
  DestroyMenu(menu);
  PostMessageW(g.window, WM_NULL, 0, 0);
  if (command != 0) ExecuteMenuCommand(command);
}

void AddTrayIcon() {
  NOTIFYICONDATAW data = {};
  data.cbSize = sizeof(data);
  data.hWnd = g.window;
  data.uID = 1;
  data.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
  data.uCallbackMessage = kTrayMessage;
  data.hIcon = g.icon != nullptr ? g.icon : LoadIconW(nullptr, IDI_APPLICATION);
  if (data.hIcon == nullptr) {
    g.trayAdded = false;
    g.trayError = 0xE0000001UL;
    return;
  }
  wcscpy(data.szTip, L"系统监视器 - CPU / 内存 / 显卡");
  SetLastError(0);
  const BOOL added = Shell_NotifyIconW(NIM_ADD, &data);
  g.trayError = added ? 0 : GetLastError();
  g.trayAdded = added != FALSE;
}

void RemoveTrayIcon() {
  NOTIFYICONDATAW data = {};
  data.cbSize = sizeof(data);
  data.hWnd = g.window;
  data.uID = 1;
  if (g.trayAdded) Shell_NotifyIconW(NIM_DELETE, &data);
  g.trayAdded = false;
}

LRESULT CALLBACK HoverWndProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
  switch (message) {
    case WM_ERASEBKGND:
      return 1;
    case WM_NCHITTEST:
      return HTTRANSPARENT;
    case WM_PAINT: {
      PAINTSTRUCT paint = {};
      HDC dc = BeginPaint(window, &paint);
      RECT rect = {};
      GetClientRect(window, &rect);
      const int width = rect.right - rect.left;
      const int height = rect.bottom - rect.top;
      if (EnsureBuffer(g.hoverBack, window, width, height)) {
        DrawHoverContent(g.hoverBack.dc, width, height);
        BitBlt(dc, 0, 0, width, height, g.hoverBack.dc, 0, 0, SRCCOPY);
      }
      EndPaint(window, &paint);
      return 0;
    }
    case WM_DESTROY:
      ReleaseBuffer(g.hoverBack);
      return 0;
    default:
      return DefWindowProcW(window, message, wParam, lParam);
  }
}

LRESULT CALLBACK MainWndProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
  if (g_taskbarCreatedMessage != 0 && message == g_taskbarCreatedMessage) {
    g.trayAdded = false;
    AddTrayIcon();
    return 0;
  }
  switch (message) {
    case WM_ERASEBKGND:
      return 1;
    case WM_PAINT: {
      PAINTSTRUCT paint = {};
      HDC dc = BeginPaint(window, &paint);
      RECT rect = {};
      GetClientRect(window, &rect);
      const int width = rect.right - rect.left;
      const int height = rect.bottom - rect.top;
      if (EnsureBuffer(g.mainBack, window, width, height)) {
        DrawMainContent(g.mainBack.dc, width, height);
        BitBlt(dc, 0, 0, width, height, g.mainBack.dc, 0, 0, SRCCOPY);
      }
      EndPaint(window, &paint);
      return 0;
    }
    case WM_TIMER:
      if (wParam == kSampleTimer) {
        if (!g.trayAdded) AddTrayIcon();
        if (IsWindowVisible(window)) {
          RefreshMetrics();
          InvalidateRect(window, nullptr, FALSE);
          if (g.hoverVisible) InvalidateRect(g.hover, nullptr, FALSE);
        }
        return 0;
      }
      break;
    case WM_MOUSEMOVE: {
      RECT client = {};
      GetClientRect(window, &client);
      const int x = static_cast<int>(static_cast<short>(LOWORD(lParam)));
      const int width = std::max(1, static_cast<int>(client.right - client.left));
      const int metric = std::max(0, std::min(kMetricCount - 1, x * kMetricCount / width));
      if (metric != g.hoverMetric) {
        g.hoverMetric = metric;
        if (g.hoverVisible) {
          PositionHover();
          InvalidateRect(g.hover, nullptr, FALSE);
        }
      }
      TRACKMOUSEEVENT tracking = {};
      tracking.cbSize = sizeof(tracking);
      tracking.dwFlags = TME_HOVER | TME_LEAVE;
      tracking.hwndTrack = window;
      tracking.dwHoverTime = 350;
      TrackMouseEvent(&tracking);
      break;
    }
    case WM_MOUSEHOVER:
      ShowHover();
      return 0;
    case WM_MOUSELEAVE:
      HideHover();
      return 0;
    case WM_LBUTTONDOWN:
      HideHover();
      ReleaseCapture();
      SendMessageW(window, WM_NCLBUTTONDOWN, HTCAPTION, 0);
      return 0;
    case WM_RBUTTONUP:
      ShowContextMenu();
      return 0;
    case WM_EXITSIZEMOVE: {
      RECT rect = {};
      GetWindowRect(window, &rect);
      SaveWindowPosition(rect.left, rect.top);
      g.hasSavedPosition = true;
      g.savedX = rect.left;
      g.savedY = rect.top;
      return 0;
    }
    case WM_MOVING:
      if (g.hoverVisible) HideHover();
      break;
    case WM_DISPLAYCHANGE: {
      RECT rect = {};
      GetWindowRect(window, &rect);
      int x = rect.left;
      int y = rect.top;
      const int width = rect.right - rect.left;
      const int height = rect.bottom - rect.top;
      ClampWindowToMonitor(window, &x, &y, width, height);
      SetWindowPos(window, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
      InvalidateRect(window, nullptr, FALSE);
      return 0;
    }
    case WM_HOTKEY:
      if (static_cast<int>(wParam) == kHotkeyId) {
        ToggleWidget();
        return 0;
      }
      break;
    case kShowFromSecondInstance:
      if (!IsWindowVisible(window)) {
        ShowWidget();
      } else {
        SetWindowPos(window, g.topmost ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
      }
      return 0;
    case kQueryTrayState:
      return g.trayAdded ? 1 : 0;
    case kQueryTrayError:
      return static_cast<LRESULT>(g.trayError);
    case kHideFromCommand:
      HideWidget();
      return 0;
    case kToggleFromCommand:
      ToggleWidget();
      return 0;
    case kAuthFromCommand:
      if (!IsWindowVisible(window)) ShowWidget();
      PromptForAuthorization();
      return 0;
    case kAppearanceFromCommand:
      if (!IsWindowVisible(window)) ShowWidget();
      PromptForAppearance();
      return 0;
    case kTokenPeriodFromCommand: {
      const int period = static_cast<int>(wParam);
      if (period >= kTokenDay && period <= kTokenYear) {
        g.tokenPeriod = period;
        WriteDword(L"TokenPeriod", static_cast<DWORD>(period));
        if (g.hoverVisible) InvalidateRect(g.hover, nullptr, FALSE);
      }
      return 0;
    }
    case kTrayMessage:
      if (LOWORD(lParam) == WM_LBUTTONUP) {
        ToggleWidget();
      } else if (LOWORD(lParam) == WM_RBUTTONUP || LOWORD(lParam) == WM_CONTEXTMENU) {
        ShowContextMenu();
      }
      return 0;
    case WM_CLOSE:
      DestroyWindow(window);
      return 0;
    case WM_DESTROY:
      KillTimer(window, kSampleTimer);
      UnregisterHotKey(window, kHotkeyId);
      RemoveTrayIcon();
      SignalSensorStop();
      g_nvml.Shutdown();
      g_cpuTemperature.Close();
      ReleaseBuffer(g.mainBack);
      if (g.hover != nullptr) DestroyWindow(g.hover);
      g.hover = nullptr;
      if (g.labelFont != nullptr) DeleteObject(g.labelFont);
      if (g.valueFont != nullptr) DeleteObject(g.valueFont);
      if (g.titleFont != nullptr) DeleteObject(g.titleFont);
      if (g.bodyFont != nullptr) DeleteObject(g.bodyFont);
      if (g.smallFont != nullptr) DeleteObject(g.smallFont);
      if (g.authTitleFont != nullptr) DeleteObject(g.authTitleFont);
      if (g.authButtonFont != nullptr) DeleteObject(g.authButtonFont);
      if (g.fixedTitleFont != nullptr) DeleteObject(g.fixedTitleFont);
      if (g.fixedBodyFont != nullptr) DeleteObject(g.fixedBodyFont);
      if (g.fixedSmallFont != nullptr) DeleteObject(g.fixedSmallFont);
      if (g.fixedValueFont != nullptr) DeleteObject(g.fixedValueFont);
      if (g.fixedButtonFont != nullptr) DeleteObject(g.fixedButtonFont);
      g.labelFont = g.valueFont = g.titleFont = g.bodyFont = g.smallFont = nullptr;
      g.authTitleFont = g.authButtonFont = nullptr;
      g.fixedTitleFont = g.fixedBodyFont = g.fixedSmallFont = g.fixedValueFont = g.fixedButtonFont = nullptr;
      PostQuitMessage(0);
      return 0;
  }
  return DefWindowProcW(window, message, wParam, lParam);
}

// ---- Self-test / diagnostics --------------------------------------------

bool WriteUtf8File(const wchar_t* path, const std::string& text) {
  HANDLE file = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL,
                            nullptr);
  if (file == INVALID_HANDLE_VALUE) return false;
  DWORD written = 0;
  const BOOL ok = WriteFile(file, text.data(), static_cast<DWORD>(text.size()), &written, nullptr);
  CloseHandle(file);
  return ok && written == text.size();
}

std::string JsonNumber(double value) {
  if (!std::isfinite(value)) return "null";
  return std::to_string(value);
}

int DumpMetrics(const wchar_t* path) {
  CpuUsageSampler cpu;
  NvmlSampler gpu;
  Metrics metrics;
  ReadCpuInfo();
  cpu.Prime();
  const bool gpuInitialized = gpu.Init();
  Sleep(800);
  const double cpuUsage = cpu.Sample();
  metrics.cpuUsage = cpuUsage >= 0.0 ? cpuUsage : -1.0;
  metrics.cpuTemp = -1.0;
  ReadSensorBridge(metrics);
  ReadMemory(metrics);
  gpu.Sample(metrics);
  metrics.gpuAvailable = gpuInitialized && metrics.gpuAvailable;

  std::string json;
  json += "{\n";
  json += "  \"cpuUsage\": " + JsonNumber(metrics.cpuUsage) + ",\n";
  json += "  \"cpuCores\": " + std::to_string(g.cores) + ",\n";
  json += "  \"cpuThreads\": " + std::to_string(g.threads) + ",\n";
  json += "  \"cpuTemp\": " + JsonNumber(metrics.cpuTemp) + ",\n";
  json += "  \"cpuTempAvailable\": ";
  json += metrics.cpuTemp >= 0.0 ? "true" : "false";
  json += ",\n";
  json += "  \"cpuTempSource\": \"";
  json += metrics.cpuTemp >= 0.0 ? "lhm-package" : "none";
  json += "\",\n";
  json += "  \"memUsage\": " + JsonNumber(metrics.memUsage) + ",\n";
  json += "  \"memTotalBytes\": " + std::to_string(metrics.memTotal) + ",\n";
  json += "  \"memAvailBytes\": " + std::to_string(metrics.memAvail) + ",\n";
  json += "  \"gpuAvailable\": ";
  json += metrics.gpuAvailable ? "true" : "false";
  json += ",\n";
  json += "  \"gpuUsage\": " + JsonNumber(metrics.gpuUsage) + ",\n";
  json += "  \"gpuTemp\": " + JsonNumber(metrics.gpuTemp) + ",\n";
  json += "  \"gpuMemTotalBytes\": " + std::to_string(metrics.gpuMemTotal) + ",\n";
  json += "  \"gpuMemUsedBytes\": " + std::to_string(metrics.gpuMemUsed) + ",\n";
  json += "  \"gpuPowerW\": " + JsonNumber(metrics.gpuPower) + ",\n";
  json += "  \"gpuFanPercent\": " + (metrics.gpuFanAvailable ? std::to_string(metrics.gpuFan) : "null") + "\n";
  json += "}\n";
  return WriteUtf8File(path, json) ? 0 : 1;
}

void CreateFonts() {
  if (g.labelFont != nullptr) DeleteObject(g.labelFont);
  if (g.valueFont != nullptr) DeleteObject(g.valueFont);
  if (g.titleFont != nullptr) DeleteObject(g.titleFont);
  if (g.bodyFont != nullptr) DeleteObject(g.bodyFont);
  if (g.smallFont != nullptr) DeleteObject(g.smallFont);
  if (g.authTitleFont != nullptr) DeleteObject(g.authTitleFont);
  if (g.authButtonFont != nullptr) DeleteObject(g.authButtonFont);
  g.labelFont = g.valueFont = g.titleFont = g.bodyFont = g.smallFont = nullptr;
  g.authTitleFont = g.authButtonFont = nullptr;
  const wchar_t* face = L"Microsoft YaHei UI";
  g.labelFont = CreateWidgetFont(9, FW_NORMAL, face);
  g.valueFont = CreateWidgetFont(17, FW_BOLD, face);
  g.titleFont = CreateWidgetFont(10, FW_SEMIBOLD, face);
  g.bodyFont = CreateWidgetFont(9, FW_NORMAL, face);
  g.smallFont = CreateWidgetFont(8, FW_NORMAL, face);
  g.authTitleFont = CreateWidgetFont(15, FW_BOLD, face);
  g.authButtonFont = CreateWidgetFont(11, FW_SEMIBOLD, face);
  if (g.fixedTitleFont == nullptr) {
    g.fixedTitleFont = CreateFixedUIFont(15, FW_BOLD, face);
    g.fixedBodyFont = CreateFixedUIFont(10, FW_NORMAL, face);
    g.fixedSmallFont = CreateFixedUIFont(8, FW_NORMAL, face);
    g.fixedValueFont = CreateFixedUIFont(12, FW_BOLD, face);
    g.fixedButtonFont = CreateFixedUIFont(10, FW_SEMIBOLD, face);
  }
}

}  // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, LPWSTR, int) {
  SetProcessDPIAware();
  if (HMODULE imm32 = LoadLibraryW(L"imm32.dll")) {
    using DisableImeFn = BOOL(WINAPI*)(DWORD);
    auto disableIme = reinterpret_cast<DisableImeFn>(GetProcAddress(imm32, "ImmDisableIME"));
    if (disableIme != nullptr) disableIme(static_cast<DWORD>(-1));
    FreeLibrary(imm32);
  }
  bool forceAuthPrompt = false;
  bool forceAppearancePrompt = false;
  int startupTokenPeriod = -1;
  int argumentCount = 0;
  LPWSTR* arguments = CommandLineToArgvW(GetCommandLineW(), &argumentCount);
  if (arguments != nullptr) {
    for (int i = 1; i < argumentCount; ++i) {
      const std::wstring argument = arguments[i];
      if (argument == L"--dump-metrics" && i + 1 < argumentCount) {
        const int result = DumpMetrics(arguments[i + 1]);
        LocalFree(arguments);
        return result;
      }
      if (argument == L"--is-running") {
        const bool running = FindWindowW(kMainClass, nullptr) != nullptr;
        LocalFree(arguments);
        return running ? 0 : 1;
      }
      const int requestedPeriod = argument == L"--token-day" ? kTokenDay
          : argument == L"--token-month" ? kTokenMonth
            : argument == L"--token-year" ? kTokenYear : -1;
      if (argument == L"--appearance" || requestedPeriod >= 0) {
        HWND existing = FindWindowW(kMainClass, nullptr);
        if (existing != nullptr) {
          if (argument == L"--appearance") PostMessageW(existing, kAppearanceFromCommand, 0, 0);
          else PostMessageW(existing, kTokenPeriodFromCommand, static_cast<WPARAM>(requestedPeriod), 0);
          LocalFree(arguments);
          return 0;
        }
        if (argument == L"--appearance") forceAppearancePrompt = true;
        else startupTokenPeriod = requestedPeriod;
        continue;
      }
      const bool isControl = argument == L"--hide" || argument == L"--toggle" || argument == L"--quit" ||
                             argument == L"--auth" || argument == L"--show";
      if (isControl) {
        HWND existing = FindWindowW(kMainClass, nullptr);
        if (existing != nullptr) {
          if (argument == L"--hide") {
            PostMessageW(existing, kHideFromCommand, 0, 0);
          } else if (argument == L"--toggle") {
            PostMessageW(existing, kToggleFromCommand, 0, 0);
          } else if (argument == L"--quit") {
            PostMessageW(existing, WM_CLOSE, 0, 0);
          } else if (argument == L"--auth") {
            PostMessageW(existing, kAuthFromCommand, 0, 0);
          } else {
            PostMessageW(existing, kShowFromSecondInstance, 0, 0);
          }
          LocalFree(arguments);
          return 0;
        }
        if (argument == L"--hide" || argument == L"--quit") {
          LocalFree(arguments);
          return 0;
        }
        if (argument == L"--auth") forceAuthPrompt = true;
      }
    }
    LocalFree(arguments);
  }
  g.forceAuthPrompt = forceAuthPrompt;

  HANDLE mutex = CreateMutexW(nullptr, TRUE, kSingleMutex);
  if (mutex != nullptr && GetLastError() == ERROR_ALREADY_EXISTS) {
    HWND existing = FindWindowW(kMainClass, nullptr);
    if (existing != nullptr) PostMessageW(existing, kShowFromSecondInstance, 0, 0);
    CloseHandle(mutex);
    return 0;
  }

  g.instance = instance;
  HDC screenDc = GetDC(nullptr);
  g.dpi = screenDc != nullptr ? GetDeviceCaps(screenDc, LOGPIXELSX) : 96;
  if (screenDc != nullptr) ReleaseDC(nullptr, screenDc);
  if (g.dpi <= 0) g.dpi = 96;

  LoadSettings();
  if (startupTokenPeriod >= kTokenDay && startupTokenPeriod <= kTokenYear) {
    g.tokenPeriod = startupTokenPeriod;
    WriteDword(L"TokenPeriod", static_cast<DWORD>(g.tokenPeriod));
  }
  ReadCpuInfo();
  CreateFonts();

  g.icon = static_cast<HICON>(LoadImageW(instance, MAKEINTRESOURCEW(IDI_APP_ICON), IMAGE_ICON, 32, 32, LR_DEFAULTCOLOR));
  if (g.icon == nullptr) g.icon = static_cast<HICON>(LoadImageW(instance, MAKEINTRESOURCEW(IDI_APP_ICON), IMAGE_ICON,
                                                                 16, 16, LR_DEFAULTCOLOR));
  if (g.icon == nullptr) g.icon = LoadIconW(nullptr, IDI_APPLICATION);

  g_cpuUsage.Prime();
  g_nvml.Init();
  ReadMemory(g.metrics);
  Sleep(120);
  RefreshMetrics();

  g_taskbarCreatedMessage = RegisterWindowMessageW(L"TaskbarCreated");
  WNDCLASSW mainClass = {};
  mainClass.style = CS_DROPSHADOW;
  mainClass.lpfnWndProc = MainWndProc;
  mainClass.hInstance = instance;
  mainClass.hIcon = g.icon;
  mainClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  mainClass.lpszClassName = kMainClass;
  if (RegisterClassW(&mainClass) == 0) return 1;

  WNDCLASSW hoverClass = {};
  hoverClass.style = CS_DROPSHADOW;
  hoverClass.lpfnWndProc = HoverWndProc;
  hoverClass.hInstance = instance;
  hoverClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  hoverClass.lpszClassName = kHoverClass;
  if (RegisterClassW(&hoverClass) == 0) return 1;

  WNDCLASSW authClass = {};
  authClass.style = CS_DROPSHADOW;
  authClass.lpfnWndProc = AuthWndProc;
  authClass.hInstance = instance;
  authClass.hIcon = g.icon;
  authClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  authClass.lpszClassName = kAuthClass;
  if (RegisterClassW(&authClass) == 0) return 1;

  WNDCLASSW appearanceClass = {};
  appearanceClass.style = CS_DROPSHADOW;
  appearanceClass.lpfnWndProc = AppearanceWndProc;
  appearanceClass.hInstance = instance;
  appearanceClass.hIcon = g.icon;
  appearanceClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  appearanceClass.lpszClassName = kAppearanceClass;
  if (RegisterClassW(&appearanceClass) == 0) return 1;

  const int width = S(kBaseWidth);
  const int height = S(kBaseHeight);
  int x = 0;
  int y = 0;
  if (g.hasSavedPosition) {
    x = g.savedX;
    y = g.savedY;
  } else {
    RECT workArea = {};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &workArea, 0);
    x = workArea.right - width - S(24);
    y = workArea.bottom - height - S(24);
  }
  ClampWindowToMonitor(nullptr, &x, &y, width, height);

  g.window = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_LAYERED | (g.topmost ? WS_EX_TOPMOST : 0), kMainClass, L"系统监视器",
                             WS_POPUP, x, y, width, height, nullptr, nullptr, instance, nullptr);
  if (g.window == nullptr) return 1;
  ApplyRoundedRegion(g.window, width, height, S(20));

  const int hoverWidth = S(kBaseHoverWidth);
  const int hoverHeight = S(kBaseHoverHeight);
  g.hover = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_LAYERED, kHoverClass, L"", WS_POPUP, 0, 0,
                            hoverWidth, hoverHeight, nullptr, nullptr, instance, nullptr);
  if (g.hover != nullptr) ApplyRoundedRegion(g.hover, hoverWidth, hoverHeight, S(18));
  ApplyLayeredAppearance();

  RegisterHotKey(g.window, kHotkeyId, kHotkeyModifiers, kHotkeyVk);
  g.lastSensorRestartAttempt = NowUnixMs();
  SetTimer(g.window, kSampleTimer, 1000, nullptr);
  ShowWidget();
  AddTrayIcon();
  bool shouldPrompt = g.authMode == kAuthNone || g.forceAuthPrompt;
  if (!shouldPrompt && g.authMode == kAuthPermanent) {
    if (!StartScheduledSensor()) shouldPrompt = true;
  }
  if (shouldPrompt) {
    g.forceAuthPrompt = false;
    PostMessageW(g.window, kAuthFromCommand, 0, 0);
  } else if (forceAppearancePrompt) {
    PostMessageW(g.window, kAppearanceFromCommand, 0, 0);
  }

  MSG message = {};
  while (GetMessageW(&message, nullptr, 0, 0) > 0) {
    TranslateMessage(&message);
    DispatchMessageW(&message);
  }

  if (g.icon != nullptr && g.icon != LoadIconW(nullptr, IDI_APPLICATION)) DestroyIcon(g.icon);
  if (mutex != nullptr) {
    ReleaseMutex(mutex);
    CloseHandle(mutex);
  }
  return static_cast<int>(message.wParam);
}
