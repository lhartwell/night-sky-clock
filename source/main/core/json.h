// Night Sky Clock. Copyright (C) 2026 Maka Hartwell. See NOTICE.txt
// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// A little help with cJSON: replies that free themselves, and lookups that never fail badly.
#include <memory>
#include "cJSON.h"

struct JsonFree {
  void operator()(cJSON *j) const { cJSON_Delete(j); }
};
using Json = std::unique_ptr<cJSON, JsonFree>;  // empty if the text was not JSON

inline Json jsonParse(const char *text) { return Json(cJSON_Parse(text)); }

inline double jsonNumber(const cJSON *o, const char *key, double otherwise = 0) {
  const cJSON *i = cJSON_GetObjectItem(o, key);
  return cJSON_IsNumber(i) ? i->valuedouble : otherwise;
}

inline const char *jsonText(const cJSON *o, const char *key) {  // "" if there is none
  const cJSON *i = cJSON_GetObjectItem(o, key);
  return cJSON_IsString(i) && i->valuestring ? i->valuestring : "";
}
