// Night Sky Clock. Copyright (C) 2026 Maka Hartwell. See NOTICE.txt
// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// Original sounds, made from math rather than recordings.
#include <stdint.h>

// The nine alarm sounds, in the order of ALARM_SOUND_NAMES, then the short ones that only flyover alerts use
enum Sound {
  S_BEEPS,
  S_CHIME,
  S_BELL,
  S_RISE,
  S_BUZZER,
  S_SATELLITE,
  S_TWINKLE,
  S_COUNTDOWN,
  S_SPACE,
  S_CHIME_SOON,
  S_CHIME_NOW,
  S_BEEP_SOON,
  S_BEEP_NOW
};

// The sound for flyover alert number n, in the order of ALERT_SOUND_NAMES. The first two have a second
// version for when the flyover starts
inline int alertSound(int n, bool now) {
  return n == 0 ? S_CHIME_SOON + now : n == 1 ? S_BEEP_SOON + now : S_SATELLITE + n - 2;
}

// Refers to a function from seconds to loudness, -1..1. It is only good while that function still exists
class Tone {
 public:
  template <class F>
  Tone(const F &f) : f(&f), call([](const void *f, float t) { return (float)(*(const F *)f)(t); }) {}
  float operator()(float t) const { return call(f, t); }

 private:
  const void *const f;
  float (*const call)(const void *, float);
};

// Plays one round of a sound through wave, which must play a tone for a number of milliseconds. Alarms repeat with
// round counting up, and some change a little each time
void playRound(int sound, int round, void (*wave)(int ms, Tone tone));
