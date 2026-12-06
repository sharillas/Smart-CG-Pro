#include <smartcg/outputs/display_output.h>

#include <windows.h>

#include <algorithm>
#include <cmath>

namespace smartcg {
namespace {

BOOL CALLBACK collect(HMONITOR monitor, HDC, LPRECT, LPARAM param) {
  auto* displays = reinterpret_cast<std::vector<DisplayInfo>*>(param);
  MONITORINFOEXW info{};
  info.cbSize = sizeof(info);
  if (!GetMonitorInfoW(monitor, &info)) return TRUE;

  DisplayInfo display{};
  display.name = info.szDevice;
  display.x = info.rcMonitor.left;
  display.y = info.rcMonitor.top;
  display.width = info.rcMonitor.right - info.rcMonitor.left;
  display.height = info.rcMonitor.bottom - info.rcMonitor.top;
  display.primary = (info.dwFlags & MONITORINFOF_PRIMARY) != 0;

  DEVMODEW mode{};
  mode.dmSize = sizeof(mode);
  display.refreshHz = 60;
  if (EnumDisplaySettingsW(info.szDevice, ENUM_CURRENT_SETTINGS, &mode) && mode.dmDisplayFrequency > 1)
    display.refreshHz = static_cast<double>(mode.dmDisplayFrequency);
  displays->push_back(std::move(display));
  return TRUE;
}

// \\.\DISPLAY10 depois de \\.\DISPLAY9.
bool byDeviceName(const DisplayInfo& a, const DisplayInfo& b) {
  if (a.name.size() != b.name.size()) return a.name.size() < b.name.size();
  return a.name < b.name;
}

}  // namespace

std::vector<DisplayInfo> listDisplays() {
  std::vector<DisplayInfo> displays;
  EnumDisplayMonitors(nullptr, nullptr, collect, reinterpret_cast<LPARAM>(&displays));
  std::sort(displays.begin(), displays.end(), byDeviceName);
  for (std::size_t i = 0; i < displays.size(); i++) displays[i].index = static_cast<int>(i) + 1;
  return displays;
}

void enableDpiAwareness() { SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2); }

FrameRate rateForRefresh(double refreshHz) {
  const int hz = static_cast<int>(std::lround(refreshHz));
  if (hz < 10 || hz > 1000) return kRate60;
  // O Windows arredonda para baixo as cadências de vídeo fracionárias.
  if (hz == 23) return {24000, 1001};
  if (hz == 29) return kRate2997;
  if (hz == 59) return kRate5994;
  if (hz == 119) return {120000, 1001};
  return {hz, 1};
}

}  // namespace smartcg
