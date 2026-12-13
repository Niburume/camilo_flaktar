#pragma once

// Select the physical NodeMCU before compiling and uploading.
#ifndef FAN_NUMBER
#define FAN_NUMBER 1
#endif

struct FanConfig {
  const char* panelId;
  const char* name;
  const char* host;
};

constexpr FanConfig FANS[] = {
  {"local", "Eldstad", "flaktar"},
  {"peer", "Fläkt på vinden (sovrum)", "flakt-2"},
  {"peer-3", "Fläkt 3", "flakt-3"},
};
constexpr int FAN_COUNT = sizeof(FANS) / sizeof(FANS[0]);
static_assert(FAN_NUMBER >= 1 && FAN_NUMBER <= FAN_COUNT, "Select fan 1, 2 or 3.");
constexpr const FanConfig& LOCAL_FAN = FANS[FAN_NUMBER - 1];
constexpr bool IS_MAIN = FAN_NUMBER == 1;

// Optional addresses for Board 1. Leave empty to discover the boards via mDNS.
// Use fixed IPv4 addresses or regular DNS names if multicast is unavailable.
constexpr char FAN_2_ADDRESS[] = "";
constexpr char FAN_3_ADDRESS[] = "";

// Leave the settings below as they are until you check the wiring on site.

// true means D8 HIGH is interpreted as app control. Set to false if reversed.
constexpr bool AUTO_WHEN_D8_HIGH = true;

// Keep -1 unless you confirm which pin tells this board the handle position.
constexpr int SELECTOR_INPUT = -1;

// If a handle input is fitted, use true if HIGH means manual, or false if LOW means manual.
constexpr bool SELECTOR_MANUAL_HIGH = true;
