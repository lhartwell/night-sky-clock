// Night Sky Clock. Copyright (C) 2026 Maka Hartwell. See NOTICE.txt
// SPDX-License-Identifier: GPL-3.0-only
#include "qr.h"
#include <stdlib.h>
#include <string.h>

bool qrMake(const char *s, uint8_t m[QR_N][QR_N]) {
  int len = strlen(s), nb = 0;
  if (len > 32) return false;
  uint8_t d[44] = {};
  auto put = [&](int v, int bits) {
    while (bits--) {
      if (v >> bits & 1) d[nb / 8] |= 128 >> nb % 8;
      nb++;
    }
  };
  put(4, 4);
  put(len, 8);
  for (int i = 0; i < len; i++) put((uint8_t)s[i], 8);
  if (nb < 272) nb += 272 - nb < 4 ? 272 - nb : 4;
  nb = (nb + 7) / 8;
  for (int k = 0; nb < 34; k++) d[nb++] = k & 1 ? 0x11 : 0xEC;
  // Reed-Solomon, 10 check bytes
  auto mul = [](int a, int b) {
    int r = 0;
    for (int i = 7; i >= 0; i--) {
      r = r << 1 ^ (r >> 7) * 0x11D;
      if (b >> i & 1) r ^= a;
    }
    return (uint8_t)r;
  };
  uint8_t g[10] = {};
  g[9] = 1;
  int root = 1;
  for (int i = 0; i < 10; i++) {
    for (int j = 0; j < 10; j++) {
      g[j] = mul(g[j], root);
      if (j < 9) g[j] ^= g[j + 1];
    }
    root = mul(root, 2);
  }
  uint8_t *e = d + 34;
  for (int i = 0; i < 34; i++) {
    uint8_t f = d[i] ^ e[0];
    memmove(e, e + 1, 9);
    e[9] = 0;
    for (int j = 0; j < 10; j++) e[j] ^= mul(g[j], f);
  }
  // the fixed patterns. 2 marks a square that is still free
  memset(m, 2, sizeof(uint8_t[QR_N][QR_N]));
  const int N = QR_N;
  auto set = [&](int x, int y, int v) {
    if (x >= 0 && y >= 0 && x < N && y < N) m[y][x] = v;
  };
  for (int i = 0; i < N; i++) set(i, 6, i % 2 == 0), set(6, i, i % 2 == 0);
  auto find = [&](int cx, int cy) {
    for (int y = -4; y <= 4; y++)
      for (int x = -4; x <= 4; x++) {
        int r = abs(x) > abs(y) ? abs(x) : abs(y);
        set(cx + x, cy + y, r != 2 && r != 4);
      }
  };
  find(3, 3);
  find(N - 4, 3);
  find(3, N - 4);
  for (int y = -2; y <= 2; y++)
    for (int x = -2; x <= 2; x++) set(18 + x, 18 + y, (abs(x) > abs(y) ? abs(x) : abs(y)) != 1);
  int f = 0x77C4;  // level L, mask 0
  auto bit = [&](int i) { return f >> i & 1; };
  for (int i = 0; i < 6; i++) set(8, i, bit(i));
  set(8, 7, bit(6));
  set(8, 8, bit(7));
  set(7, 8, bit(8));
  for (int i = 9; i < 15; i++) set(14 - i, 8, bit(i));
  for (int i = 0; i < 8; i++) set(N - 1 - i, 8, bit(i));
  for (int i = 8; i < 15; i++) set(8, N - 15 + i, bit(i));
  set(8, N - 8, 1);
  // the data, zigzag from the bottom right
  int k = 0;
  for (int r = N - 1; r >= 1; r -= 2) {
    if (r == 6) r = 5;
    for (int v = 0; v < N; v++)
      for (int j = 0; j < 2; j++) {
        int x = r - j, y = ((r + 1) & 2) == 0 ? N - 1 - v : v;
        if (m[y][x] != 2) continue;
        int b = k < 352 ? d[k / 8] >> (7 - k % 8) & 1 : 0;
        k++;
        m[y][x] = b ^ ((x + y) % 2 == 0);
      }
  }
  return true;
}
