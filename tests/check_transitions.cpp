#include "../relay_control.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <iostream>
#include <vector>

constexpr unsigned char speeds[] = {1, 2, 3, 4, 5};
constexpr unsigned char enable = 8;

struct Event {
  unsigned char pin;
  bool high;
  unsigned long ms;
};

struct Trace {
  std::array<bool, 9> level{};
  std::vector<Event> writes;
  std::vector<unsigned long> waits;
  unsigned long ms = 0;

  void write(unsigned char pin, bool high) {
    level.at(pin) = high;
    assert(std::count(level.begin() + 1, level.begin() + 6, true) <= 1);
    writes.push_back({pin, high, ms});
  }

  void waitMs(unsigned long duration) {
    waits.push_back(duration);
    ms += duration;
  }

  void clearEvents() {
    writes.clear();
    waits.clear();
    ms = 0;
  }
};

void check(RelayControl<Trace>& control, Trace& io, int target) {
  io.clearEvents(); // Keep the output levels left by the previous command.
  assert(control.command(target));
  assert(control.lastCommand() == target);
  assert(io.writes.size() == 6);
  if (target == 0) {
    assert(io.waits.empty());
    assert(io.writes.front().pin == enable);
    for (const Event& e : io.writes) assert(!e.high && e.ms == 0);
  } else {
    assert(io.waits == std::vector<unsigned long>{50});
    std::array<bool, 6> lowered{};
    for (int i = 0; i < 4; ++i) {
      const Event& e = io.writes[i];
      assert(e.pin >= 1 && e.pin <= 5 && e.pin != target);
      assert(!lowered[e.pin] && !e.high && e.ms == 0);
      lowered[e.pin] = true;
    }
    const Event& selected = io.writes[4];
    const Event& enabled = io.writes[5];
    assert(selected.pin == target && selected.high && selected.ms == 50);
    assert(enabled.pin == enable && enabled.high && enabled.ms == 50);
  }
  for (auto pin : speeds) assert(io.level[pin] == (pin == target));
  assert(io.level[enable] == (target != 0));
}

int main() {
  for (int from = 0; from <= 5; ++from) {
    for (int to = 0; to <= 5; ++to) {
      Trace io;
      RelayControl<Trace> control(io, speeds, enable);
      check(control, io, from);
      check(control, io, to);
    }
  }

  Trace io;
  RelayControl<Trace> control(io, speeds, enable);
  for (int speed : {5, 2, 2, 0, 3, 1}) check(control, io, speed);
  io.clearEvents();
  for (int invalid : {-1, 6, 100}) assert(!control.command(invalid));
  assert(io.writes.empty() && io.waits.empty() && control.lastCommand() == 1);
  std::cout << "PASS: all 36 transitions, consecutive commands, invalid speeds\n";
}
