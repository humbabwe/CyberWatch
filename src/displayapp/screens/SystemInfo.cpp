#include <FreeRTOS.h>
#include <algorithm>
#include <task.h>
#include "displayapp/screens/SystemInfo.h"
#include <cstring>
#include <cstdio>
#include <lvgl/lvgl.h>
#include "displayapp/DisplayApp.h"
#include "displayapp/screens/Label.h"
#include "components/ble/AppleNotificationCenterClient.h"
#include "Version.h"
#include "BootloaderVersion.h"
#include "components/battery/BatteryController.h"
#include "components/ble/BleController.h"
#include "components/brightness/BrightnessController.h"
#include "components/datetime/DateTimeController.h"
#include "components/motion/MotionController.h"
#include "drivers/Watchdog.h"
#include "displayapp/InfiniTimeTheme.h"

using namespace Pinetime::Applications::Screens;

namespace {
  const char* ToString(const Pinetime::Controllers::MotionController::DeviceTypes deviceType) {
    switch (deviceType) {
      case Pinetime::Controllers::MotionController::DeviceTypes::BMA421:
        return "BMA421";
      case Pinetime::Controllers::MotionController::DeviceTypes::BMA425:
        return "BMA425";
      case Pinetime::Controllers::MotionController::DeviceTypes::Unknown:
        return "???";
    }
    return "???";
  }
}

SystemInfo::SystemInfo(Pinetime::Applications::DisplayApp* app,
                       Pinetime::Controllers::DateTime& dateTimeController,
                       const Pinetime::Controllers::Battery& batteryController,
                       Pinetime::Controllers::BrightnessController& brightnessController,
                       const Pinetime::Controllers::Ble& bleController,
                       const Pinetime::Drivers::Watchdog& watchdog,
                       Pinetime::Controllers::MotionController& motionController,
                       const Pinetime::Drivers::Cst816S& touchPanel,
                       const Pinetime::Drivers::SpiNorFlash& spiNorFlash)
  : dateTimeController {dateTimeController},
    batteryController {batteryController},
    brightnessController {brightnessController},
    bleController {bleController},
    watchdog {watchdog},
    motionController {motionController},
    touchPanel {touchPanel},
    spiNorFlash {spiNorFlash},
    screens {app,
             0,
             {[this]() -> std::unique_ptr<Screen> {
                return CreateScreenCyberAlert();
              },
              [this]() -> std::unique_ptr<Screen> {
                return CreateScreenCyberAlertLog();
              },
              [this]() -> std::unique_ptr<Screen> {
                return CreateScreen1();
              },
              [this]() -> std::unique_ptr<Screen> {
                return CreateScreen2();
              },
              [this]() -> std::unique_ptr<Screen> {
                return CreateScreen3();
              },
              [this]() -> std::unique_ptr<Screen> {
                return CreateScreen4();
              },
              [this]() -> std::unique_ptr<Screen> {
                return CreateScreen5();
              }},
             Screens::ScreenListModes::UpDown} {
}

SystemInfo::~SystemInfo() {
  lv_obj_clean(lv_scr_act());
}

bool SystemInfo::OnTouchEvent(Pinetime::Applications::TouchEvents event) {
  return screens.OnTouchEvent(event);
}

std::unique_ptr<Screen> SystemInfo::CreateScreen1() {
  lv_obj_t* label = lv_label_create(lv_scr_act(), nullptr);
  lv_label_set_recolor(label, true);
  lv_label_set_text_fmt(label,
                        "#00b000 CyberWatch#\n#006000 By:Hum#\n\n"
                        "#006000 Version# %ld.%ld.%ld\n"
                        "#006000 Short Ref# %s\n"
                        "#006000 Build date#\n"
                        "%s\n"
                        "%s\n\n"
                        "#006000 Bootloader# %s",
                        Version::Major(),
                        Version::Minor(),
                        Version::Patch(),
                        Version::GitCommitHash(),
                        __DATE__,
                        __TIME__,
                        BootloaderVersion::VersionString());
  lv_label_set_align(label, LV_LABEL_ALIGN_CENTER);
  lv_obj_align(label, lv_scr_act(), LV_ALIGN_CENTER, 0, 0);
  return std::make_unique<Screens::Label>(2, 7, label);
}

std::unique_ptr<Screen> SystemInfo::CreateScreen2() {
  auto batteryPercent = batteryController.PercentRemaining();
  const auto* resetReason = [this]() {
    switch (watchdog.GetResetReason()) {
      case Drivers::Watchdog::ResetReason::Watchdog:
        return "wtdg";
      case Drivers::Watchdog::ResetReason::HardReset:
        return "hardr";
      case Drivers::Watchdog::ResetReason::NFC:
        return "nfc";
      case Drivers::Watchdog::ResetReason::SoftReset:
        return "softr";
      case Drivers::Watchdog::ResetReason::CpuLockup:
        return "cpulock";
      case Drivers::Watchdog::ResetReason::SystemOff:
        return "off";
      case Drivers::Watchdog::ResetReason::LpComp:
        return "lpcomp";
      case Drivers::Watchdog::ResetReason::DebugInterface:
        return "dbg";
      case Drivers::Watchdog::ResetReason::ResetPin:
        return "rst";
      default:
        return "?";
    }
  }();

  // uptime
  static constexpr uint32_t secondsInADay = 60 * 60 * 24;
  static constexpr uint32_t secondsInAnHour = 60 * 60;
  static constexpr uint32_t secondsInAMinute = 60;
  uint32_t uptimeSeconds = dateTimeController.Uptime().count();
  uint32_t uptimeDays = (uptimeSeconds / secondsInADay);
  uptimeSeconds = uptimeSeconds % secondsInADay;
  uint32_t uptimeHours = uptimeSeconds / secondsInAnHour;
  uptimeSeconds = uptimeSeconds % secondsInAnHour;
  uint32_t uptimeMinutes = uptimeSeconds / secondsInAMinute;
  uptimeSeconds = uptimeSeconds % secondsInAMinute;
  // TODO handle more than 100 days of uptime

#ifndef TARGET_DEVICE_NAME
  #define TARGET_DEVICE_NAME "UNKNOWN"
#endif

  lv_obj_t* label = lv_label_create(lv_scr_act(), nullptr);
  lv_label_set_recolor(label, true);
  lv_label_set_text_fmt(label,
                        "#006000 Date# %04d-%02d-%02d\n"
                        "#006000 Time# %02d:%02d:%02d\n"
                        "#006000 Uptime#\n %02lud %02lu:%02lu:%02lu\n"
                        "#006000 Battery# %d%%/%03imV\n"
                        "#006000 Backlight# %s\n"
                        "#006000 Last reset# %s\n"
                        "#006000 Accel.# %s\n"
                        "#006000 Touch.# %x.%x.%x\n"
                        "#006000 Model# %s",
                        dateTimeController.Year(),
                        static_cast<uint8_t>(dateTimeController.Month()),
                        dateTimeController.Day(),
                        dateTimeController.Hours(),
                        dateTimeController.Minutes(),
                        dateTimeController.Seconds(),
                        uptimeDays,
                        uptimeHours,
                        uptimeMinutes,
                        uptimeSeconds,
                        batteryPercent,
                        batteryController.Voltage(),
                        brightnessController.ToString(),
                        resetReason,
                        ToString(motionController.DeviceType()),
                        touchPanel.GetChipId(),
                        touchPanel.GetVendorId(),
                        touchPanel.GetFwVersion(),
                        TARGET_DEVICE_NAME);
  lv_obj_align(label, lv_scr_act(), LV_ALIGN_CENTER, 0, 0);
  return std::make_unique<Screens::Label>(3, 7, label);
}

extern int mallocFailedCount;
extern int stackOverflowCount;
std::unique_ptr<Screen> SystemInfo::CreateScreen3() {
  lv_mem_monitor_t mon;
  lv_mem_monitor(&mon);

  lv_obj_t* label = lv_label_create(lv_scr_act(), nullptr);
  lv_label_set_recolor(label, true);
  const auto& bleAddr = bleController.Address();
  auto spiFlashId = spiNorFlash.GetIdentification();
  lv_label_set_text_fmt(label,
                        "#006000 BLE MAC#\n"
                        " %02x:%02x:%02x:%02x:%02x:%02x\n"
                        "\n"
                        "#006000 SPI Flash# %02x-%02x-%02x\n"
                        "\n"
                        "#006000 Memory heap#\n"
                        " #006000 Free# %d/%d\n"
                        " #006000 Min free# %d\n"
                        " #006000 Alloc err# %d\n"
                        " #006000 Ovrfl err# %d",
                        bleAddr[5],
                        bleAddr[4],
                        bleAddr[3],
                        bleAddr[2],
                        bleAddr[1],
                        bleAddr[0],
                        spiFlashId.manufacturer,
                        spiFlashId.type,
                        spiFlashId.density,
                        xPortGetFreeHeapSize(),
                        xPortGetHeapSize(),
                        xPortGetMinimumEverFreeHeapSize(),
                        mallocFailedCount,
                        stackOverflowCount);
  lv_obj_align(label, lv_scr_act(), LV_ALIGN_CENTER, 0, 0);
  return std::make_unique<Screens::Label>(4, 7, label);
}

bool SystemInfo::sortById(const TaskStatus_t& lhs, const TaskStatus_t& rhs) {
  return lhs.xTaskNumber < rhs.xTaskNumber;
}

std::unique_ptr<Screen> SystemInfo::CreateScreen4() {
  static constexpr uint8_t maxTaskCount = 9;
  TaskStatus_t tasksStatus[maxTaskCount];

  lv_obj_t* infoTask = lv_table_create(lv_scr_act(), nullptr);
  lv_table_set_col_cnt(infoTask, 4);
  lv_table_set_row_cnt(infoTask, maxTaskCount + 1);
  lv_obj_set_style_local_pad_all(infoTask, LV_TABLE_PART_CELL1, LV_STATE_DEFAULT, 0);
  lv_obj_set_style_local_border_color(infoTask, LV_TABLE_PART_CELL1, LV_STATE_DEFAULT, Colors::greenDim);

  lv_table_set_cell_value(infoTask, 0, 0, "#");
  lv_table_set_col_width(infoTask, 0, 30);
  lv_table_set_cell_value(infoTask, 0, 1, "S"); // State
  lv_table_set_col_width(infoTask, 1, 30);
  lv_table_set_cell_value(infoTask, 0, 2, "Task");
  lv_table_set_col_width(infoTask, 2, 80);
  lv_table_set_cell_value(infoTask, 0, 3, "Free");
  lv_table_set_col_width(infoTask, 3, 90);

  auto nb = uxTaskGetSystemState(tasksStatus, maxTaskCount, nullptr);
// g++ emits a spurious warning (and thus error because we compile with -Werror)
// due to the way std::sort is implemented
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Warray-bounds"
  std::sort(tasksStatus, tasksStatus + nb, sortById);
#pragma GCC diagnostic pop
  for (uint8_t i = 0; i < nb && i < maxTaskCount; i++) {
    char buffer[11] = {0};

    snprintf(buffer, sizeof(buffer), "%lu", tasksStatus[i].xTaskNumber);
    lv_table_set_cell_value(infoTask, i + 1, 0, buffer);
    switch (tasksStatus[i].eCurrentState) {
      case eReady:
      case eRunning:
        buffer[0] = 'R';
        break;
      case eBlocked:
        buffer[0] = 'B';
        break;
      case eSuspended:
        buffer[0] = 'S';
        break;
      case eDeleted:
        buffer[0] = 'D';
        break;
      default:
        buffer[0] = 'I'; // Invalid
        break;
    }
    buffer[1] = '\0';
    lv_table_set_cell_value(infoTask, i + 1, 1, buffer);
    lv_table_set_cell_value(infoTask, i + 1, 2, tasksStatus[i].pcTaskName);
    if (tasksStatus[i].usStackHighWaterMark < 20) {
      snprintf(buffer, sizeof(buffer), "%" PRIu16 " low", tasksStatus[i].usStackHighWaterMark);
    } else {
      snprintf(buffer, sizeof(buffer), "%" PRIu16, tasksStatus[i].usStackHighWaterMark);
    }
    lv_table_set_cell_value(infoTask, i + 1, 3, buffer);
  }
  return std::make_unique<Screens::Label>(5, 7, infoTask);
}

std::unique_ptr<Screen> SystemInfo::CreateScreen5() {
  lv_obj_t* label = lv_label_create(lv_scr_act(), nullptr);
  lv_label_set_recolor(label, true);
  lv_label_set_text_static(label,
                           "Software Licensed\n"
                           "under the terms of\n"
                           "the GNU General\n"
                           "Public License v3\n"
                           "#006000 Source code#\n"
                           "#00b000 github.com/#\n"
                           "#00b000 humbabwe/CyberWatch#\n"
                           "#006000 (InfiniTime fork)#");
  lv_label_set_align(label, LV_LABEL_ALIGN_CENTER);
  lv_obj_align(label, lv_scr_act(), LV_ALIGN_CENTER, 0, 0);
  return std::make_unique<Screens::Label>(6, 7, label);
}

// CyberWatch: how far CyberAlert gets with the iPhone, for troubleshooting
std::unique_ptr<Screen> SystemInfo::CreateScreenCyberAlert() {
  const auto* ancs = Pinetime::Controllers::AppleNotificationCenterClient::Instance();
  lv_obj_t* label = lv_label_create(lv_scr_act(), nullptr);
  lv_label_set_recolor(label, true);
  lv_label_set_long_mode(label, LV_LABEL_LONG_BREAK);
  lv_obj_set_width(label, 236);
  if (ancs == nullptr) {
    lv_label_set_text_static(label, "#00b000 CyberAlert#\nNot running");
  } else {
    const auto& d = ancs->Diag();
    const char* app = d.lastApp[0] == '\0' ? "-" : d.lastApp.data();
    // Messages' ID is long; show only the part after the last dot
    const char* dot = std::strrchr(app, '.');
    lv_label_set_text_fmt(label,
                          "#00b000 CyberAlert#\n"
                          "#006000 Link#   %s\n"
                          "#006000 iPhone# %s\n"
                          "#006000 Tries#  %d  #006000 Err# %d\n"
                          "#006000 Events# %d\n"
                          "#006000 Got#    %d  #006000 Shown# %d\n"
                          "#006000 Last#   %s\n"
                          "#006000 Rx#     %d @%d\n"
                          "#006000 NS#     %d/%d\n"
                          "#006000 DS#     %d/%d",
                          d.encrypted ? "secure" : "open",
                          ancs->StateName(),
                          d.tries,
                          d.lastError,
                          d.events,
                          d.fetched,
                          d.shown,
                          dot != nullptr ? dot + 1 : app,
                          d.rx,
                          d.lastRxHandle,
                          d.nsHandle,
                          d.nsCccd,
                          d.dsHandle,
                          d.dsCccd);
  }
  lv_obj_align(label, lv_scr_act(), LV_ALIGN_IN_TOP_LEFT, 4, 4);
  return std::make_unique<Screens::Label>(0, 7, label);
}

// CyberWatch: the last few things the iPhone sent, for troubleshooting
std::unique_ptr<Screen> SystemInfo::CreateScreenCyberAlertLog() {
  const auto* ancs = Pinetime::Controllers::AppleNotificationCenterClient::Instance();
  lv_obj_t* label = lv_label_create(lv_scr_act(), nullptr);
  lv_label_set_recolor(label, true);
  lv_label_set_long_mode(label, LV_LABEL_LONG_BREAK);
  lv_obj_set_width(label, 236);
  if (ancs == nullptr) {
    lv_label_set_text_static(label, "#00b000 CyberAlert log#\nNot running");
  } else {
    const auto& d = ancs->Diag();
    static char text[400];
    int n = snprintf(text, sizeof(text), "#00b000 New %d Upd %d Del %d#\n", d.added, d.modified, d.removed);
    static constexpr const char* names[] = {"new", "upd", "del"};
    for (const auto& e : d.recentEvents) {
      if (e.id == 0xff || n >= static_cast<int>(sizeof(text))) {
        continue;
      }
      n += snprintf(text + n,
                    sizeof(text) - n,
                    "%s c%d f%d #%u\n",
                    e.id < 3 ? names[e.id] : "?",
                    e.category,
                    e.flags,
                    static_cast<unsigned>(e.uid));
    }
    for (size_t i = 0; i < d.recentApps.size(); i++) {
      if (d.recentApps[i][0] == '\0' || n >= static_cast<int>(sizeof(text))) {
        continue;
      }
      n += snprintf(text + n, sizeof(text) - n, "#006000 %c# %s\n", d.recentResults[i], d.recentApps[i].data());
    }
    lv_label_set_text(label, text);
  }
  lv_obj_align(label, lv_scr_act(), LV_ALIGN_IN_TOP_LEFT, 4, 4);
  return std::make_unique<Screens::Label>(1, 7, label);
}
