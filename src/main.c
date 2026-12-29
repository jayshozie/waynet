/**
 * SPDX-License-Identifier: AGPL-3.0-only
 * Copyright (C)  2026  The waynet Authors
 */

/* third-party headers */
#define NOB_IMPLEMENTATION
/* custom headers */
#include <json.h>
#include <net.h>
#include <setup.h>
/* system headers */
#include <errno.h>
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <time.h>

volatile sig_atomic_t running = true;

static u64 get_time(struct timespec *ts)
{
	timespec_get(ts, TIME_MONOTONIC);
	return ((u64)S_TO_NS(ts->tv_sec) + (u64)ts->tv_nsec);
}

int main()
{
	int err, result = 0;
	struct nwctx ctx = {};
	struct route_da routes = {};
	struct link_da links = {};
	struct conn_stat_da prevs = {};
	struct timespec ts;
	SB json = {};
	u64 now_ns = 0, next_ms = 0, timeout_ms;
	if (timespec_get(&ts, TIME_MONOTONIC) == 0) return 1;

	if ((err = setup_signals()) != 0) return err;
	if (!setup_stdout()) return 1;
	if (!nwctx_init(&ctx)) return 1;

	struct pollfd fd = {
		.events = POLLIN,
	};
	if (ctx.rt_event_sock)
		fd.fd = mnl_socket_get_fd(ctx.rt_event_sock);
	else
		fd.fd = INVALID_FD;

	while (running) {
		if (!fetch_default_routes(&ctx, &routes)) return_defer(1);
		if (!fetch_active_links(&ctx, &routes, &links)) return_defer(1);
		if (!fetch_wifi_info(&ctx, &links)) return_defer(1);

		now_ns = get_time(&ts);
		update_rates(&links, &prevs, now_ns);

		build_json(&json, &links);
		size_t written = fwrite(json.items, sizeof(char), json.count, stdout);
		i32 flush_res = fflush(stdout);
		int err_no = errno;
		if (written < json.count || flush_res == EOF || ferror(stdout) != 0) {
			if (err_no != EPIPE) result = 1;
			break;
		}

		if ((u64)NS_TO_MS(now_ns) >= next_ms)
			next_ms = (u64)NS_TO_MS(now_ns) + (u64)S_TO_MS(1);
		timeout_ms = next_ms - (u64)NS_TO_MS(now_ns);

		int ret = poll(&fd, 1, timeout_ms);
		if (ret < 0) {
			err = errno;
			if (err == EINTR)
				continue;
			else
				break;
		} else if (ret == 0) {
			next_ms += (u64)S_TO_MS(1);
		} else if (fd.revents & POLLERR || fd.revents & POLLHUP
				   || fd.revents & POLLNVAL) {
			mnl_socket_close(ctx.rt_event_sock);
			ctx.rt_event_sock = nullptr;
			fd.fd = INVALID_FD;
		} else if (fd.revents & POLLIN) {
			drain_events(ctx.rt_event_sock, ctx.buf, sizeof(ctx.buf));
		}
	}

defer:
	nwctx_destroyer(&ctx);
	if (routes.items) da_free(routes);
	if (links.items) da_free(links);
	if (prevs.items) da_free(prevs);
	if (json.items) da_free(json);
	return result;
}
