#ifndef JSON_H
#define JSON_H
/**
 * SPDX-License-Identifier: AGPL-3.0-only
 * Copyright (C)  2026  The waynet Authors
 */

#include <defs.h>
#include <net.h>
#include <stddef.h>

#define KIB_IN_BYTES_D ((f64)(1ULL << 10))
#define MIB_IN_BYTES_D ((f64)(1ULL << 20))
#define GIB_IN_BYTES_D ((f64)(1ULL << 30))
#define TIB_IN_BYTES_D ((f64)(1ULL << 40))

#define RSSI_MIN (-100)
#define RSSI_MAX (-50)
static_assert(RSSI_MIN < RSSI_MAX, "RSSI_MIN has to be smaller than RSSI_MAX!");

/** Puts info defined in `links` into `out`.
 * @out: String builder that links will be builded on.
 * @links: All the links that will be put to `out`.
 */
extern void build_json(SB *out, struct link_da *links);

#endif /* JSON_H */
