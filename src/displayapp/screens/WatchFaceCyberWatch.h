#pragma once

// CyberWatch main screen: "CYBERWATCH" at the top, a jagged hospital-monitor
// heart line scrolling right to left with a spike on each detected heartbeat,
// and "AGENT HUMBY: FINE / CAUTION / DANGER" at the bottom. The whole screen
// is green, orange or red to match, or purple for POISON: heart rate up while
// sitting still (no steps for a while), which is the watch's best guess at
// drinking. It can't tell that apart from coffee or stress. No time and no BPM number on purpose:
// swipe left for the Terminal readout.

#ifndef CYBERWATCH_STILL_MS
  #define CYBERWATCH_STILL_MS (10u * 60u * 1000u)
#endif

#include <array>
#include <cstdint>
#include <lvgl/lvgl.h>
#include "displayapp/apps/Apps.h"
#include "displayapp/Controllers.h"
#include "displayapp/screens/Screen.h"

namespace Pinetime {
  namespace Controllers {
    class HeartRateController;
    class MotionController;
    class Settings;
  }

  namespace Applications {
    namespace Screens {

      class WatchFaceCyberWatch : public Screen {
      public:
        WatchFaceCyberWatch(Controllers::HeartRateController& heartRateController,
                            Controllers::MotionController& motionController,
                            Controllers::Settings& settingsController);
        ~WatchFaceCyberWatch() override;

        void Refresh() override;

      private:
        enum class Level : uint8_t { Offline, Fine, Caution, Danger, Poison };

        static constexpr uint16_t tickMs = 100; // target screen update rate (10 per second)
        static constexpr uint16_t pointMs = 33; // one point per 33 ms, fine enough for a sharp spike
        static constexpr lv_coord_t stepX = 2;  // pixels per point: scrolls 60 px a second
        static constexpr uint8_t pointCount = 240 / stepX + 1;
        static constexpr lv_coord_t baselineY = 132;
        static constexpr uint16_t minimumSpikeGapMs = 300;
        static constexpr uint32_t offlineAfterMs = 120000; // no heart reading for 2 minutes: OFFLINE
        static constexpr uint32_t averageWindowMs = 10000; // the line and status follow a 10 second average
        static constexpr float defaultBpm = 60.0f;          // until there's a reading: a calm resting beat
        static constexpr uint8_t hysteresisBpm = 3;
        static constexpr uint32_t stillMs = CYBERWATCH_STILL_MS; // no steps for this long counts as sitting still

        // Guarding against bad sensor readings (tune these after wearing it)
        static constexpr uint32_t levelHoldMs = 10000;   // a new status must hold this long before it shows
        static constexpr uint8_t maxJumpBpm = 25;        // a reading this far from the average is suspect...
        static constexpr uint32_t jumpConfirmMs = 5000;  // ...unless it keeps up this long
        static constexpr int32_t swingingSpeed = 250;    // motion this strong = arm swinging (shake-to-wake is 150)
        static constexpr uint32_t swingSettleMs = 3000;  // counts as moving this long after swinging stops (no POISON)

        void UpdateLevel(bool alive, uint32_t elapsedMs);
        float AverageBpm() const;
        bool IsSittingStill();
        void ApplyLevel();
        int8_t NextOffset(bool reading);

        Controllers::HeartRateController& heartRateController;
        Controllers::MotionController& motionController;
        Controllers::Settings& settingsController;

        std::array<lv_point_t, pointCount> points {};
        int8_t spikeIndex = -1; // position in the spike shape, -1 when not drawing one
        uint32_t lastBeatCount = 0;
        uint32_t sinceSpikeMs = 0;
        uint32_t sinceReadingMs = 0;
        float displayBpm = defaultBpm;
        uint32_t sampleAccumMs = 0;
        uint32_t openTick = 0;
        uint32_t jumpMs = 0;      // how long readings have been far from the average
        uint32_t sinceSwingMs = swingSettleMs;
        Level pendingLevel = Level::Offline;
        uint32_t pendingLevelMs = 0;
        Level level = Level::Offline;
        bool levelShown = false;
        uint32_t noiseSeed = 12345;
        uint32_t lastTick = 0;
        uint32_t pendingMs = 0; // time not yet turned into points

        lv_obj_t* labelTitle;
        lv_obj_t* line;
        lv_obj_t* labelStatus;
        lv_task_t* taskRefresh;
      };
    }

    template <>
    struct WatchFaceTraits<WatchFace::CyberWatch> {
      static constexpr WatchFace watchFace = WatchFace::CyberWatch;
      static constexpr const char* name = "CyberWatch";

      static Screens::Screen* Create(AppControllers& controllers) {
        return new Screens::WatchFaceCyberWatch(controllers.heartRateController,
                                                controllers.motionController,
                                                controllers.settingsController);
      };

      static bool IsAvailable(Pinetime::Controllers::FS& /*filesystem*/) {
        return true;
      }
    };
  }
}
