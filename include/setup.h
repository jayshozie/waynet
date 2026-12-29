#ifndef SETUP_H
#define SETUP_H
/**
 * SPDX-License-Identifier: AGPL-3.0-only
 * Copyright (C)  2026  The waynet Authors
 */

#include <defs.h>

extern volatile sig_atomic_t running;

/** TODO: Write function definition
 * @signo: Ignored
 */
extern void signal_handler(i32 signo);
/** Sets up relevant actions for SIGTERM, SIGINT, and SIGPIPE.
 */
extern i32 setup_signals();
/** Sets up stdout to be line-buffered.
 */
extern bool setup_stdout();

#endif /* SETUP_H */
