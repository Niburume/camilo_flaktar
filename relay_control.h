#pragma once

// IO supplies write(pin, high) and waitMs(ms) for GPIO or a simulated trace.
template<class IO>
class RelayControl {
public:
  RelayControl(IO& io, const unsigned char (&speeds)[5], unsigned char enable)
      : io_(io), speeds_(speeds), enable_(enable) {}

  bool command(int speed) {
    if (speed < 0 || speed > 5) return false;
    if (speed == 0) io_.write(enable_, false);
    for (int i = 0; i < 5; ++i) {
      if (i + 1 != speed) io_.write(speeds_[i], false);
    }
    if (speed != 0) {
      io_.waitMs(50);
      io_.write(speeds_[speed - 1], true);
      io_.write(enable_, true);
    }
    last_ = speed;
    return true;
  }

  int lastCommand() const { return last_; }

private:
  IO& io_;
  const unsigned char (&speeds_)[5];
  unsigned char enable_;
  int last_ = 0;
};
