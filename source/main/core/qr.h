// Night Sky Clock. Copyright (C) 2026 Maka Hartwell. See NOTICE.txt
// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// A small QR code maker for web addresses up to 32 letters: always 25 x 25 squares (version 2, error level L, mask 0).
#include <stdint.h>

constexpr int QR_N = 25;
bool qrMake(const char *text, uint8_t cells[QR_N][QR_N]);  // 1 = black. false if the text is too long
