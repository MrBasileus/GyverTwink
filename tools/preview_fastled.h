#pragma once
// Только цвет, палитры и шум FastLED 3.5.0, без драйверов платы.
#include <cstdint>
#include <cstring>
#include <cmath>
#include <algorithm>
#define __INC_LED_SYSDEFS_H
#define FASTLED_NAMESPACE_BEGIN
#define FASTLED_NAMESPACE_END
#define FASTLED_USING_NAMESPACE
#include "fastled_config.h"
#include "fastled_progmem.h"
#include "lib8tion.h"
#include "pixeltypes.h"
#include "hsv2rgb.h"
#include "colorutils.h"
#include "colorpalettes.h"
#include "noise.h"
