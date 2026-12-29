#ifndef DEFS_H
#define DEFS_H
/**
 * SPDX-License-Identifier: AGPL-3.0-only
 * Copyright (C)  2026  The waynet Authors
 */

#include <signal.h>

#include <nob.h>

/* whether main loop should continue (atomic) */
extern volatile sig_atomic_t running;

/* short-hand typedefs */
typedef String_View SV;
typedef String_Builder SB;
typedef int8_t i8;
typedef int16_t i16;
typedef int32_t i32;
typedef int64_t i64;
typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef double f64;

/* somewhat useful macros */
#define MIN(a, b) (((a) < (b)) ? (a) : (b))
#define MAX(a, b) (((a) > (b)) ? (a) : (b))
#define CLAMP(x, min, max) (MAX((min), MIN((x), (max))))
#define countof(a) ((sizeof((a))) / (sizeof((a)[0])))

#endif /* DEFS_H */
