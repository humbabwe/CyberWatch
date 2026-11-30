#include "displayapp/screens/WatchFaceCyberWatch.h"
#include <algorithm>
#include "components/heartrate/HeartRateController.h"
#include "components/motion/MotionController.h"
#include "components/settings/Settings.h"
#include "displayapp/InfiniTimeTheme.h"

using namespace Pinetime::Applications::Screens;

namespace {
  // One heartbeat on the line, a point every 33 ms (2 px), in pixels from the
  // baseline (negative is up): small dip, tall narrow spike, deep dip, a short
  // flat stretch, then a low rounded bump.
  constexpr int8_t spikeShape[] = {4, 6, -28, -62, -20, 18, 26, 8, 0, 0, 0, 0, -3, -6, -8, -8, -6, -3, 0};
  constexpr int8_t spikeLength = sizeof(spikeShape) / sizeof(spikeShape[0]);

  constexpr lv_color_t red = LV_COLOR_MAKE(0xff, 0x10, 0x10);
  constexpr lv_color_t purple = LV_COLOR_MAKE(0xb0, 0x40, 0xff);

  // Step tracking outlives the screen (it's rebuilt every time the watch wakes),
  // so sitting still keeps counting while the screen is off
  bool stepsTracked = false;

  // Heart rate history also outlives the screen, so waking the watch shows the
  // recent average straight away instead of starting from nothing
  struct Sample {
    uint8_t bpm;
    uint32_t tick;
  };
  std::array<Sample, 12> samples {};
  uint8_t sampleNext = 0;
  bool everRead = false;
  uint32_t lastReadingTick = 0;
  float lastAverage = 0.0f;
  uint32_t lastStepCount = 0;
  uint32_t stillSinceTick = 0;
}

WatchFaceCyberWatch::WatchFaceCyberWatch(Controllers::HeartRateController& heartRateController,
                                         Controllers::MotionController& motionController,
                                         Controllers::Settings& settingsController)
  : heartRateController {heartRateController}, motionController {motionController}, settingsController {settingsController} {
  lv_obj_set_style_local_bg_color(lv_scr_act(), LV_OBJ_PART_MAIN, LV_STATE_DEFAULT, LV_COLOR_BLACK);

  labelTitle = lv_label_create(lv_scr_act(), nullptr);
  lv_obj_set_style_local_text_letter_space(labelTitle, LV_LABEL_PART_MAIN, LV_STATE_DEFAULT, 4);
  lv_label_set_text_static(labelTitle, "CYBERWATCH");
  lv_obj_align(labelTitle, nullptr, LV_ALIGN_IN_TOP_MID, 0, 8);

  for (uint8_t i = 0; i < pointCount; i++) {
    points[i] = {static_cast<lv_coord_t>(i * stepX), baselineY};
  }
  line = lv_line_create(lv_scr_act(), nullptr);
  lv_obj_set_style_local_line_width(line, LV_LINE_PART_MAIN, LV_STATE_DEFAULT, 3);
  lv_obj_set_style_local_line_rounded(line, LV_LINE_PART_MAIN, LV_STATE_DEFAULT, true);
  lv_line_set_points(line, points.data(), pointCount);
  lv_obj_set_pos(line, 0, 0);

  labelStatus = lv_label_create(lv_scr_act(), nullptr);
  lv_label_set_long_mode(labelStatus, LV_LABEL_LONG_CROP);
  lv_obj_set_width(labelStatus, 240);
  lv_label_set_align(labelStatus, LV_LABEL_ALIGN_CENTER);
  lv_obj_set_pos(labelStatus, 0, 212);

  ApplyLevel();

  // Keep the sensor on, and fast, while this screen shows
  lastBeatCount = heartRateController.BeatCount();
  if (heartRateController.State() == Controllers::HeartRateController::States::Stopped) {
    heartRateController.Enable();
  }
  heartRateController.SetFastSampling(true);

  lastTick = lv_tick_get();
  openTick = lastTick;
  taskRefresh = lv_task_create(RefreshTaskCallback, tickMs, LV_TASK_PRIO_MID, this);
}

WatchFaceCyberWatch::~WatchFaceCyberWatch() {
  heartRateController.SetFastSampling(false);
  lv_task_del(taskRefresh);
  lv_obj_clean(lv_scr_act());
}

void WatchFaceCyberWatch::Refresh() {
  // Go by the clock, not by frames, so the line keeps a steady speed even if
  // a redraw runs slow
  const uint32_t elapsedMs = std::min<uint32_t>(lv_tick_elaps(lastTick), 1000);
  lastTick = lv_tick_get();

  const uint8_t bpm = heartRateController.HeartRate();
  const bool reading = heartRateController.State() == Controllers::HeartRateController::States::Running && bpm > 0;

  if (reading) {
    everRead = true;
    lastReadingTick = lv_tick_get();
  }
  // Time without a reading. Opening the screen starts a fresh grace period, so
  // raising the wrist never lands on OFFLINE straight away.
  const uint32_t sinceOpen = lv_tick_elaps(openTick);
  const uint32_t sinceLast = everRead ? lv_tick_elaps(lastReadingTick) : sinceOpen;
  sinceReadingMs = std::min(sinceOpen, sinceLast);
  const bool alive = sinceReadingMs < offlineAfterMs;

  // Once a second, add the current reading to the history (unless it's a sudden jump
  // that hasn't kept up for a few seconds yet)
  sampleAccumMs += elapsedMs;
  if (sampleAccumMs >= 1000) {
    sampleAccumMs = 0;
    if (reading) {
      bool useReading = true;
      const float current = AverageBpm();
      if (current > 0.0f) {
        const float diff = static_cast<float>(bpm) - current;
        if (diff > maxJumpBpm || diff < -static_cast<float>(maxJumpBpm)) {
          jumpMs += 1000;
          useReading = jumpMs >= jumpConfirmMs;
        } else {
          jumpMs = 0;
        }
      }
      if (useReading) {
        samples[sampleNext] = {bpm, lv_tick_get()};
        sampleNext = (sampleNext + 1) % samples.size();
      }
    }
  }

  // The rate the line beats at: the 10 second average, else the last average if
  // it's recent, else a resting 60
  float average = AverageBpm();
  if (average > 0.0f) {
    lastAverage = average;
  } else if (lastAverage > 0.0f && everRead && sinceLast < offlineAfterMs) {
    average = lastAverage;
  } else {
    average = defaultBpm;
  }
  displayBpm = average;

  // Evenly spaced beats at that rate, rather than every raw blip from the sensor
  sinceSpikeMs += elapsedMs;
  const uint32_t beatIntervalMs = static_cast<uint32_t>(60000.0f / std::max(30.0f, displayBpm));
  if (alive && spikeIndex < 0 && sinceSpikeMs >= beatIntervalMs) {
    spikeIndex = 0;
    sinceSpikeMs = 0;
  }

  // Scroll left by however many points that much time is worth, and add them on the right
  pendingMs += elapsedMs;
  const uint8_t newPoints = static_cast<uint8_t>(std::min<uint32_t>(pendingMs / pointMs, pointCount));
  pendingMs -= newPoints * pointMs;
  if (newPoints > 0) {
    for (uint8_t i = 0; i + newPoints < pointCount; i++) {
      points[i].y = points[i + newPoints].y;
    }
    for (uint8_t i = pointCount - newPoints; i < pointCount; i++) {
      points[i].y = static_cast<lv_coord_t>(baselineY + NextOffset(alive));
    }
    lv_line_set_points(line, points.data(), pointCount);
  }

  UpdateLevel(alive, elapsedMs);
}

float WatchFaceCyberWatch::AverageBpm() const {
  // Average of the readings from the last 10 seconds
  uint32_t total = 0;
  uint8_t count = 0;
  for (const auto& sample : samples) {
    if (sample.bpm > 0 && lv_tick_elaps(sample.tick) <= averageWindowMs) {
      total += sample.bpm;
      count++;
    }
  }
  return count == 0 ? 0.0f : static_cast<float>(total) / count;
}

int8_t WatchFaceCyberWatch::NextOffset(bool alive) {
  if (spikeIndex >= 0) {
    const int8_t offset = spikeShape[spikeIndex++];
    if (spikeIndex >= spikeLength) {
      spikeIndex = -1;
    }
    return offset;
  }
  if (!alive) {
    return 0; // flatline
  }
  // A little jitter so the line looks live between beats
  noiseSeed = noiseSeed * 1103515245u + 12345u;
  return static_cast<int8_t>(static_cast<int>((noiseSeed >> 16) % 3) - 1);
}

void WatchFaceCyberWatch::UpdateLevel(bool alive, uint32_t elapsedMs) {
  Level newLevel = level;

  if (!alive) {
    newLevel = Level::Offline;
  } else {
    const float smoothedBpm = displayBpm;
    // Arm swinging hard (running, a tennis swing, a lift). Readings still count
    // (exercise is exactly when CAUTION and DANGER should show); moving only rules out POISON.
    if (motionController.CurrentShakeSpeed() >= swingingSpeed) {
      sinceSwingMs = 0;
    } else if (sinceSwingMs < swingSettleMs) {
      sinceSwingMs += elapsedMs;
    }
    const bool swinging = sinceSwingMs < swingSettleMs;

    const float caution = settingsController.GetAgentCautionBpm();
    const float danger = settingsController.GetAgentDangerBpm();
    const float poison = settingsController.GetAgentPoisonBpm();
    // Going up needs the cutoff; coming back down needs to drop a little below it
    const float down = hysteresisBpm;

    // Heart rate up while sitting still: POISON. Up while moving is exercise.
    const float poisonCutoff = level == Level::Poison ? poison - down : poison;
    if (IsSittingStill() && !swinging && smoothedBpm >= poisonCutoff) {
      newLevel = Level::Poison;
    } else {
      switch (level) {
        case Level::Offline:
        case Level::Poison:
        case Level::Fine:
          newLevel = smoothedBpm >= danger ? Level::Danger : smoothedBpm >= caution ? Level::Caution : Level::Fine;
          break;
        case Level::Caution:
          newLevel = smoothedBpm >= danger ? Level::Danger : smoothedBpm < caution - down ? Level::Fine : Level::Caution;
          break;
        case Level::Danger:
          newLevel = smoothedBpm >= danger - down ? Level::Danger : smoothedBpm >= caution ? Level::Caution : Level::Fine;
          break;
      }
    }
  }

  // A new status has to hold for a while before it shows, so a short bad patch
  // can't flash DANGER or POISON. Going OFFLINE, and the first reading after
  // OFFLINE, show right away.
  if (newLevel == level) {
    pendingLevelMs = 0;
  } else if (newLevel == Level::Offline || level == Level::Offline) {
    pendingLevelMs = levelHoldMs;
  } else if (newLevel != pendingLevel) {
    pendingLevel = newLevel;
    pendingLevelMs = 0;
  } else {
    pendingLevelMs += elapsedMs;
  }

  if ((newLevel != level && pendingLevelMs >= levelHoldMs) || !levelShown) {
    level = newLevel;
    pendingLevelMs = 0;
    ApplyLevel();
  }
}

bool WatchFaceCyberWatch::IsSittingStill() {
  const uint32_t steps = motionController.NbSteps();
  const uint32_t now = lv_tick_get();
  if (!stepsTracked || steps != lastStepCount) {
    stepsTracked = true;
    lastStepCount = steps;
    stillSinceTick = now;
  }
  return lv_tick_elaps(stillSinceTick) >= stillMs;
}

void WatchFaceCyberWatch::ApplyLevel() {
  lv_color_t color = Colors::green;
  const char* text = "AGENT HUMBY: FINE";
  switch (level) {
    case Level::Offline:
      color = Colors::gray;
      text = "AGENT HUMBY: OFFLINE";
      break;
    case Level::Fine:
      break;
    case Level::Caution:
      color = Colors::orange;
      text = "AGENT HUMBY: CAUTION";
      break;
    case Level::Danger:
      color = red;
      text = "AGENT HUMBY: DANGER";
      break;
    case Level::Poison:
      color = purple;
      text = "AGENT HUMBY: POISON";
      break;
  }
  lv_obj_set_style_local_text_color(labelTitle, LV_LABEL_PART_MAIN, LV_STATE_DEFAULT, color);
  lv_obj_set_style_local_line_color(line, LV_LINE_PART_MAIN, LV_STATE_DEFAULT, color);
  lv_obj_set_style_local_text_color(labelStatus, LV_LABEL_PART_MAIN, LV_STATE_DEFAULT, color);
  lv_label_set_text_static(labelStatus, text);
  levelShown = true;
}
