#ifndef NET_H
#define NET_H
/**
 * SPDX-License-Identifier: AGPL-3.0-only
 * Copyright (C)  2026  The waynet Authors
 */
/* clang-format off */

/* custom headers */
#include <defs.h>

/* third-party headers */
#include <libmnl/libmnl.h>

/* system headers */
#include <errno.h>
#include <linux/if.h>
#include <time.h>
#define BUF_SIZE MNL_SOCKET_DUMP_SIZE

/* network context (optimized for min size) */
struct nwctx {
	struct mnl_socket *genl_sock;
	struct mnl_socket *rt_query_sock;
	struct mnl_socket *rt_event_sock;
	u32 seq;
	u16 nl80211_id;
	alignas(struct nlmsghdr) char buf[BUF_SIZE];
};

struct metric {
	bool has;
	u32  metric;
};

struct route {
	struct metric v4;
	struct metric v6;
	u32 ifindex;
};
/* nob-compatible dynamic array */
struct route_da {
	size_t count;
	size_t capacity;
	struct route *items;
};

#define SSID_SIZE (32 + 1) /* 32 characters + null byte */
static_assert(SSID_SIZE == 33);
/* (optimized for min size) */
struct link {
	/* transfer info */
	struct {
		struct {
			f64 rx;
			f64 tx;
		} rate;
		struct {
			u64 rx;
			u64 tx;
		} byte;
	};
	bool has_stats;

	/* route info */
	struct route route;
	char ifname[IFNAMSIZ];
	bool is_tunnel;

	/* wifi information */
	bool is_wifi;
	struct {
		char ssid[SSID_SIZE];
		u8 ssid_len;
	};
	/* signal strength*/
	struct {
		bool has_rssi;
		i8 rssi_dbm;
	};
};
/* nob-compatible dynamic array */
struct link_da {
	size_t count;
	size_t capacity;
	struct link *items;
};
/* a bundle of routes and links to be passed to link_cb */
struct rl_bundle {
	const struct route_da *routes;
	struct link_da  *links;
};

#define EV_KRNL_DRPD_EVS (errno == ENOBUFS)
#define MS_TO_NS(ms) ((ms) * 1000ULL * 1000ULL)
#define NS_TO_MS(ns) ((ns) / (1000ULL * 1000ULL))
#define NS_TO_S(ns) ((ns) * (1e-9))
#define S_TO_NS(s) ((u64)(s) * (1000ULL * 1000ULL * 1000ULL))
#define S_TO_MS(s) ((u64)(s) * 1000ULL)

struct conn_stat {
	u32 ifindex;
	struct {
		f64 rx;
		f64 tx;
	} rate;
	struct {
		u64 rx;
		u64 tx;
	} byte;
	u64 ns;
};
/* nob-compatible dynamic array */
struct conn_stat_da {
	size_t count;
	size_t capacity;
	struct conn_stat *items;
};

/* clang-format on */
/*---------------   F U N C T I O N   D E F I N I T I O N S   ----------------*/

/*                              SETUP FUNCTIONS                               */

/** Destroys the network context `ctx`.
 * @ctx: Context to be destroyed.
 */
extern void nwctx_destroyer(struct nwctx *ctx);
/** Initializes the network context `ctx`.
 * @ctx: Context to be initialized. Has to be either 0-init'd or malloc'd.
 */
extern bool nwctx_init(struct nwctx *ctx);
/** Fetches all default routes on the machine. (IPv4: 0.0.0.0/0 | IPv6: ::/0)
 *
 * @ctx: Main network context.
 * @routes: Payload. All default routes will be put here. (0-init'd or malloc'd)
 */
extern bool fetch_default_routes(struct nwctx *ctx, struct route_da *routes);
/** Fetches all active links using the default routes gotten from
 * `fetch_default_routes` `routes`.
 *
 * @ctx: Main network context.
 * @routes: Routes from which the active links will be extracted. (RO)
 * @links: Payload. All active links will be put here. (0-init'd or malloc'd)
 */
extern bool fetch_active_links(struct nwctx *ctx, const struct route_da *routes,
							   struct link_da *links);
/** Fetches WiFi info of all links in `links`, and stores them in `links`.
 *
 * @ctx: Main network context.
 * @links: Iterated to get the info, then stored back in `links`.
 */
extern bool fetch_wifi_info(struct nwctx *ctx, struct link_da *links);

extern void drain_events(struct mnl_socket *ev_sock, void *buf, size_t cap);
extern void update_rates(struct link_da *links, struct conn_stat_da *prevs,
						 u64 now_ns);

#endif /* NET_H */
