/**
 * SPDX-License-Identifier: AGPL-3.0-only
 * Copyright (C)  2026  The waynet Authors
 */
#include <setup.h>

void signal_handler(i32 signo)
{
	UNUSED(signo);
	running = false;
}
i32 setup_signals()
{
	struct sigaction sa = {};
	/* handle SIGTERM */
	sa.sa_handler = signal_handler;
	if (sigemptyset(&sa.sa_mask) == -1) return errno;
	if (sigaction(SIGTERM, &sa, nullptr) == -1) return errno;
	/* handle SIGINT */
	if (sigemptyset(&sa.sa_mask) == -1) return errno;
	if (sigaction(SIGINT, &sa, nullptr) == -1) return errno;
	/* handle SIGPIPE */
	sa.sa_handler = SIG_IGN;
	if (sigemptyset(&sa.sa_mask) == -1) return errno;
	if (sigaction(SIGPIPE, &sa, nullptr) == -1) return errno;

	return 0;
}
bool setup_stdout()
{
	return (setvbuf(stdout, nullptr, _IOLBF, 0) == 0);
}
