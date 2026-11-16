/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Mark Gutierrez */
/* math.h for the device build only (fm1.toml device_include): the JieLi toolchain has no libm headers, so the bounce
 * engine's few calls (bounce/bounce.c: sinf, cosf, sqrtf, powf) go to fm1-base's fastmath, as the rest of the app's
 * do. The host and its tests use the real libm. */
#pragma once
#include "fastmath.h"
#define sinf fm_sinf
#define cosf fm_cosf
#define sqrtf fm_sqrtf
#define powf fm_powf
#define fabsf fm_fabsf
#define floorf fm_floorf
