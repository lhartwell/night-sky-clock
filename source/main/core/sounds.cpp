// Night Sky Clock. Copyright (C) 2026 Maka Hartwell. See NOTICE.txt
// SPDX-License-Identifier: GPL-3.0-only
#include "sounds.h"
#include <algorithm>
#include <math.h>

void playRound(int sound, int round, void (*wave)(int ms, Tone tone)) {
  constexpr float P = 6.2831853f;
  auto hush = [](float) { return 0.f; };
  // fades the ends over 5 ms, so they do not click
  auto edge = [](float t, float length) { return std::clamp(std::min(t, length - t) * 200, 0.f, 1.f); };
  auto notes = [&](const float *hz, int n) {
    for (int i = 0; i < n; i++)
      wave(300, [&, f = hz[i]](float t) {
        return .81818f * fminf(1, t * 200) * expf(-t * 7) * (sinf(P * f * t) + .25f * sinf(P * 2 * f * t));
      });
  };
  auto beeps = [&](int n) {
    for (int i = 0; i < n; i++) wave(270, [&](float t) { return .90909f * edge(t, .155f) * sinf(P * 2000 * t); });
  };
  switch (sound) {
    case S_BEEPS: {
      for (int i = 0; i < 4; i++) {
        wave(90, [&](float t) { return .9f * edge(t, .09f) * sinf(P * 2000 * t); });
        wave(60, hush);
      }
      wave(500, hush);
      break;
    }
    case S_CHIME: {
      static const float N[] = {659.3f, 830.6f, 987.8f, 1318.5f};
      for (float f : N)
        wave(300,
             [&](float t) { return .8f * edge(t, 1) * expf(-t * 6) * (sinf(P * f * t) + .25f * sinf(P * 2 * f * t)); });
      wave(700, hush);
      break;
    }
    case S_BELL: {
      wave(1500, [&](float t) {
        return .4f * edge(t, 1.5f) *
               (expf(-2 * t) * sinf(P * 740 * t) + .7f * expf(-3 * t) * sinf(P * 1487 * t) +
                .5f * expf(-5 * t) * sinf(P * 2042 * t) + .3f * expf(-9 * t) * sinf(P * 3990 * t));
      });
      break;
    }
    case S_RISE: {
      float g = .2f + round * .08f;
      if (g > .9f) g = .9f;
      static const float N[] = {523.3f, 659.3f, 784.f};
      for (float f : N) wave(450, [&](float t) { return g * sinf(3.14159f * t / .45f) * sinf(P * f * t); });
      wave(650, hush);
      break;
    }
    case S_BUZZER: {
      for (int i = 0; i < 3; i++) {
        wave(330, [&](float t) {
          return .32f * edge(t, .33f) *
                 (sinf(P * 480 * t) + sinf(P * 1440 * t) / 1.5f + sinf(P * 2400 * t) / 2 + sinf(P * 620 * t));
        });
        wave(150, hush);
      }
      wave(350, hush);
      break;
    }
    case S_SATELLITE: {
      for (int i = 0; i < 4; i++) {
        wave(280, [&](float t) { return .8f * edge(t, .28f) * sinf(P * 1450 * t + .6f * sinf(P * 9 * t)); });
        wave(270, hush);
      }
      wave(400, hush);
      break;
    }
    case S_TWINKLE: {
      static const float N[] = {1046.5f, 1568.f, 1318.5f, 2093.f, 1760.f, 2637.f, 1568.f, 3136.f};
      for (int i = 0; i < 12; i++) {
        float f = N[(i * 5 + round * 3) % 8], g = N[((i + 7) * 5 + round * 3) % 8],
              h = N[((i + 6) * 5 + round * 3) % 8];
        wave(150, [&](float t) {
          return .42f *
                 (fminf(1, t * 400) * expf(-9 * t) * sinf(P * f * t) +
                  expf(-9 * (t + .15f)) * sinf(P * g * (t + .15f)) + expf(-9 * (t + .3f)) * sinf(P * h * (t + .3f)));
        });
      }
      wave(500, hush);
      break;
    }
    case S_COUNTDOWN: {
      for (int i = 0; i < 5; i++) {
        wave(110, [&](float t) { return .75f * edge(t, .11f) * sinf(P * 988 * t); });
        wave(490, hush);
      }
      uint32_t r = 7;
      float lp = 0;
      wave(2200, [&](float t) {
        r = r * 1664525u + 1013904223u;
        float n = (int32_t)r / 2147483648.f;
        lp += (n - lp) * .22f;
        float e = fminf(1, t * 2.5f) * fminf(1, (2.2f - t) * 1.6f);
        return e * (1.1f * lp + .35f * sinf(P * (180 * t + 170 * t * t)));
      });
      wave(500, hush);
      break;
    }
    case S_SPACE: {
      static const float R[] = {220.f, 196.f, 261.6f, 174.6f};
      float f = R[round & 3];
      wave(3000, [&](float t) {
        float e = sinf(3.14159f * t / 3), m = .75f + .25f * sinf(P * .8f * t);
        return .3f * e * m *
               (sinf(P * f * t) + sinf(P * f * 1.005f * t) + .8f * sinf(P * f * 1.5f * t) +
                .5f * sinf(P * f * 3.01f * t) * m);
      });
      break;
    }
    case S_CHIME_SOON: {
      static const float N[] = {659.3f, 830.6f, 987.8f};
      notes(N, 3);
      break;
    }
    case S_CHIME_NOW: {
      static const float N[] = {987.8f, 1318.5f, 987.8f, 1318.5f};
      notes(N, 4);
      break;
    }
    case S_BEEP_SOON: beeps(3); break;
    case S_BEEP_NOW: beeps(5); break;
  }
}
