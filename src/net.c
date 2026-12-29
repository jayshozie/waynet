/**
 * SPDX-License-Identifier: AGPL-3.0-only
 * Copyright (C)  2026  The waynet Authors
 */
#include <libmnl/libmnl.h>
#include <linux/genetlink.h>
#include <linux/if.h>
#include <linux/if_arp.h>
#include <linux/if_link.h>
#include <linux/netlink.h>
#include <linux/nl80211.h>
#include <linux/rtnetlink.h>
#include <poll.h>
#include <stdckdint.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>

#include <defs.h>
#include <net.h>

/* TODO: audit the includes */

/** TODO: separate these functions into other files
 * this file is getting too long.
 */

/*                             CALLBACK FUNCTIONS                             */
/** WARN: These are written as `mnl_cb_t` function types, and are only used as
 * the callback functions in `mnl_cb_run` function calls. Don't use theem for
 * anything else.
 */

/** Gets the family ID from `nlh`s attributes and stores it in `data`.
 * @nlh: Netlink Message Header
 * @data: Payload which will be returned.
 */
static int family_id_cb(const struct nlmsghdr *nlh, void *data)
{
	u16 *out_fam_id = (u16 *)data;
	struct nlattr *attr;
	mnl_attr_for_each(attr, nlh, sizeof(struct genlmsghdr))
	{
		if (mnl_attr_get_type(attr) == CTRL_ATTR_FAMILY_ID) {
			if (mnl_attr_validate(attr, MNL_TYPE_U16) == -1)
				return MNL_CB_ERROR;
			else
				*out_fam_id = mnl_attr_get_u16(attr);
		}
	}
	return MNL_CB_OK;
}
/** Gets all valid routes from `nlh`s attributes and stores 'em in `data`.
 * @nlh: Netlink Message Header
 * @data: Payload which will be returned.
 */
static int route_cb(const struct nlmsghdr *nlh, void *data)
{
	if (mnl_nlmsg_get_payload_len(nlh) < sizeof(struct rtmsg))
		return MNL_CB_ERROR;
	struct rtmsg *rtm = mnl_nlmsg_get_payload(nlh);
	if (rtm->rtm_dst_len != 0 || rtm->rtm_table != RT_TABLE_MAIN
		|| rtm->rtm_type != RTN_UNICAST
		|| (rtm->rtm_family != AF_INET && rtm->rtm_family != AF_INET6))
		return MNL_CB_OK;

	struct nlattr *attr;
	bool has_oif = false;
	u32 oif = 0, metric = 0, family = rtm->rtm_family;
	mnl_attr_for_each(attr, nlh, sizeof(struct rtmsg))
	{
		switch (mnl_attr_get_type(attr)) {
		case RTA_OIF:
			if (mnl_attr_validate(attr, MNL_TYPE_U32) == -1)
				return MNL_CB_ERROR;
			oif = mnl_attr_get_u32(attr);
			has_oif = true;
			break;
		case RTA_PRIORITY:
			if (mnl_attr_validate(attr, MNL_TYPE_U32) == -1)
				return MNL_CB_ERROR;
			metric = mnl_attr_get_u32(attr);
			break;
		}
	}
	if (!has_oif) return MNL_CB_OK;
	struct route_da *routes = (struct route_da *)data;
	struct route *entry = nullptr;
	da_foreach(struct route, curr, routes)
	{
		if (curr->ifindex == oif) {
			entry = curr;
			break;
		}
	}
	if (!entry) {
		struct route empty = {
			.ifindex = oif,
		};
		da_append(routes, empty);
		entry = &routes->items[routes->count - 1];
	}

	/* can't be anything else, we check at the beginning */
	switch (family) {
	case AF_INET6:
		if (!entry->v6.has || metric < entry->v6.metric) {
			entry->v6.has = true;
			entry->v6.metric = metric;
		}
		break;
	case AF_INET:
		if (!entry->v4.has || metric < entry->v4.metric) {
			entry->v4.has = true;
			entry->v4.metric = metric;
		}
		break;
	}

	return MNL_CB_OK;
}
/** Gets all valid* links from `nlh`s attributes and stores 'em in `data`.
 * @nlh: Netlink Message Header
 * @data: Payload which will be returned.
 * *: Valid as in qualifies for both `IFF_UP` and `IFF_RUNNING`.
 */
static int link_cb(const struct nlmsghdr *nlh, void *data)
{
	if (mnl_nlmsg_get_payload_len(nlh) < sizeof(struct ifinfomsg))
		return MNL_CB_ERROR;
	struct rl_bundle *bundle = (struct rl_bundle *)data;
	struct nlattr *attr;
	const struct ifinfomsg *ifi = mnl_nlmsg_get_payload(nlh);

	if (ifi->ifi_index <= 0) return MNL_CB_OK;
	if ((ifi->ifi_flags & (IFF_UP | IFF_RUNNING)) != (IFF_UP | IFF_RUNNING))
		return MNL_CB_OK;

	const struct route *match = nullptr;
	da_foreach(struct route, route, bundle->routes)
	{
		if (route->ifindex == (u32)ifi->ifi_index) {
			match = route;
			break;
		}
	}
	if (!match) return MNL_CB_OK;

	struct link link = {
		.route = *match,
		.is_tunnel = (ifi->ifi_type != ARPHRD_ETHER),
	};
	bool has_name = false;
	mnl_attr_for_each(attr, nlh, sizeof(struct ifinfomsg))
	{
		switch (mnl_attr_get_type(attr)) {
		case IFLA_IFNAME:
			if (mnl_attr_validate(attr, MNL_TYPE_NUL_STRING) == -1)
				return MNL_CB_ERROR;
			snprintf(link.ifname, sizeof(link.ifname), "%s",
					 mnl_attr_get_str(attr));
			has_name = true;
			break;
		case IFLA_STATS64:
			if (mnl_attr_get_payload_len(attr)
				>= sizeof(struct rtnl_link_stats64)) {
				struct rtnl_link_stats64 conn_stat;
				memcpy(&conn_stat, mnl_attr_get_payload(attr),
					   sizeof(conn_stat));
				link.byte.rx = conn_stat.rx_bytes;
				link.byte.tx = conn_stat.tx_bytes;
				link.has_stats = true;
			}
			break;
		}
	}
	if (has_name) da_append(bundle->links, link);

	return MNL_CB_OK;
}
/** TODO: Write function definition.
 * @nlh: Netlink Message Header
 * @data: Payload which will be returned.
 */
static int wifi_iface_cb(const struct nlmsghdr *nlh, void *data)
{
	if (mnl_nlmsg_get_payload_len(nlh) < sizeof(struct genlmsghdr))
		return MNL_CB_ERROR;

	struct nlattr *attr;
	u32 ifindex = 0;
	bool has_ifindex = false;
	char *ssid = nullptr;
	u16 ssid_len = 0;
	mnl_attr_for_each(attr, nlh, sizeof(struct genlmsghdr))
	{
		switch (mnl_attr_get_type(attr)) {
		case NL80211_ATTR_IFINDEX:
			if (mnl_attr_validate(attr, MNL_TYPE_U32) == -1)
				return MNL_CB_ERROR;
			has_ifindex = true;
			ifindex = mnl_attr_get_u32(attr);
			break;
		case NL80211_ATTR_SSID:
			ssid = mnl_attr_get_payload(attr);
			ssid_len = mnl_attr_get_payload_len(attr);
			break;
		}
	}
	if (!has_ifindex) return MNL_CB_OK;

	struct link_da *links = (struct link_da *)data;
	da_foreach(struct link, curr, links)
	{
		if (curr->route.ifindex == ifindex) {
			curr->is_wifi = true;
			if (ssid && ssid_len > 0) {
				curr->ssid_len = (u8)MIN(ssid_len, (sizeof(curr->ssid) - 1));
				memcpy(curr->ssid, ssid, curr->ssid_len);
			} else {
				curr->ssid_len = 0;
			}
			curr->ssid[curr->ssid_len] = '\0';
			break;
		}
	}
	return MNL_CB_OK;
}
/** TODO: Write function definition.
 * @nlh: Netlink Message Header
 * @data: Payload which will be returned.
 */
static int wifi_station_cb(const struct nlmsghdr *nlh, void *data)
{
	if (mnl_nlmsg_get_payload_len(nlh) < sizeof(struct genlmsghdr))
		return MNL_CB_ERROR;

	struct nlattr *attr;
	struct link *link = data;
	mnl_attr_for_each(attr, nlh, sizeof(struct genlmsghdr))
	{
		switch (mnl_attr_get_type(attr)) {
		case NL80211_ATTR_STA_INFO:
			if (mnl_attr_validate(attr, MNL_TYPE_NESTED) == -1)
				return MNL_CB_ERROR;
			struct nlattr *sinfo = nullptr;
			mnl_attr_for_each_nested(sinfo, attr)
			{
				switch (mnl_attr_get_type(sinfo)) {
				case NL80211_STA_INFO_SIGNAL:
					if (mnl_attr_validate(sinfo, MNL_TYPE_U8) == -1)
						return MNL_CB_ERROR;
					link->has_rssi = true;
					link->rssi_dbm = (i8)mnl_attr_get_u8(sinfo);
					break;
				case NL80211_STA_INFO_SIGNAL_AVG:
					if (!link->has_rssi) {
						if (mnl_attr_validate(sinfo, MNL_TYPE_U8) == -1)
							return MNL_CB_ERROR;
						link->has_rssi = true;
						link->rssi_dbm = (i8)mnl_attr_get_u8(sinfo);
					}
					break;
				}
			}
			break;
		}
	}
	return MNL_CB_OK;
}

/*                             INTERNAL FUNCTIONS                             */

static inline u64 u64_sub_or_zero(u64 a, u64 b)
{
	u64 res;
	return ckd_sub(&res, a, b) ? 0 : res;
}

/** Opens a Netlink socket on `bus` with groups `groups`.
 * @bus: Bus for the socket to be opened for.
 * @groups: Groups for the socket to be in.
 */
static struct mnl_socket *open_nl_socket(i32 bus, u32 groups)
{
	struct mnl_socket *sock = mnl_socket_open2(bus, SOCK_CLOEXEC);
	if (!sock) return nullptr;
	if (mnl_socket_bind(sock, groups, MNL_SOCKET_AUTOPID) == -1) {
		mnl_socket_close(sock);
		return nullptr;
	}
	return sock;
}
/** General query runner.
 * @sock: Socket to be used.
 * @buf: Buffer which contains the request.
 * @buf_cap: Capacity of `buf`.
 * @req_len: Length of the outgoing request.
 * @seq: Sequence number.
 * @cb: Callback function for the raw data to be parsed. (given above)
 * @data: Buffer which the answer will be put in.
 */
static bool run_query(struct mnl_socket *sock, void *buf, size_t buf_cap,
					  size_t req_len, u32 seq, mnl_cb_t cb, void *data)
{
	u32 portid = mnl_socket_get_portid(sock);
	if (mnl_socket_sendto(sock, buf, req_len) < 0) return false;
	bool done = false;
	while (!done) {
		ssize_t n = 0;
		if ((n = mnl_socket_recvfrom(sock, buf, buf_cap)) < 0)
			return false;
		else if (n == 0)
			return false;

		i32 ret = mnl_cb_run(buf, (size_t)n, seq, portid, cb, data);
		switch (ret) {
		case MNL_CB_ERROR:
			return false;
		case MNL_CB_STOP:
			done = true;
			break;
		case MNL_CB_OK:
			continue;
		}
	}
	return true;
}
/** Resolves the Netlink 802.11 ID.
 * @ctx: Main network context used.
 */
static bool resolve_nl80211_id(struct nwctx *ctx)
{
	ctx->nl80211_id = 0;
	struct nlmsghdr *nlh = mnl_nlmsg_put_header(ctx->buf);
	nlh->nlmsg_type = GENL_ID_CTRL;
	nlh->nlmsg_flags = NLM_F_REQUEST | NLM_F_ACK;
	nlh->nlmsg_seq = ++ctx->seq;

	struct genlmsghdr *genlh
		= mnl_nlmsg_put_extra_header(nlh, sizeof(struct genlmsghdr));
	genlh->cmd = CTRL_CMD_GETFAMILY;
	genlh->version = 1;
	mnl_attr_put_strz(nlh, CTRL_ATTR_FAMILY_NAME, "nl80211");

	bool query_success = run_query(ctx->genl_sock, ctx->buf, sizeof(ctx->buf),
								   nlh->nlmsg_len, nlh->nlmsg_seq, family_id_cb,
								   &ctx->nl80211_id);
	if (!query_success) return false;
	if (ctx->nl80211_id != 0)
		return true;
	else
		return false;
}

/* clang-format off */
static struct conn_stat *find_conn_stat(struct conn_stat_da *prevs, u32 ifindex)
{
	da_foreach(struct conn_stat, prev, prevs)
		if (prev->ifindex == ifindex) return prev;
	return nullptr;
}
/* clang-format on */

/*                              PUBLIC FUNCTIONS                              */

void nwctx_destroyer(struct nwctx *ctx)
{
	if (ctx) {
		ctx->nl80211_id = 0;
		ctx->seq = 0;
		if (ctx->genl_sock) {
			mnl_socket_close(ctx->genl_sock);
			ctx->genl_sock = nullptr;
		}
		if (ctx->rt_query_sock) {
			mnl_socket_close(ctx->rt_query_sock);
			ctx->rt_query_sock = nullptr;
		}
		if (ctx->rt_event_sock) {
			mnl_socket_close(ctx->rt_event_sock);
			ctx->rt_event_sock = nullptr;
		}
	}
}

bool nwctx_init(struct nwctx *ctx)
{
	bool result = true;

	/* netlink route socket for queries */
	ctx->rt_query_sock = open_nl_socket(NETLINK_ROUTE, 0);
	if (!ctx->rt_query_sock) return_defer(false);

	/* netlink generic socket */
	ctx->genl_sock = open_nl_socket(NETLINK_GENERIC, 0);
	if (!ctx->genl_sock || !resolve_nl80211_id(ctx)) {
		if (ctx->genl_sock) mnl_socket_close(ctx->genl_sock);
		ctx->genl_sock = nullptr;
		ctx->nl80211_id = 0;
	}

	/* netlink route socket for events */
	ctx->rt_event_sock = open_nl_socket(
		NETLINK_ROUTE, RTMGRP_LINK | RTMGRP_IPV4_ROUTE | RTMGRP_IPV6_ROUTE);
	if (!ctx->rt_event_sock) ctx->rt_event_sock = nullptr;

defer:
	if (!result) nwctx_destroyer(ctx);
	return result;
}

bool fetch_default_routes(struct nwctx *ctx, struct route_da *routes)
{
	routes->count = 0;
	struct nlmsghdr *nlh = mnl_nlmsg_put_header(ctx->buf);
	nlh->nlmsg_type = RTM_GETROUTE;
	nlh->nlmsg_flags = NLM_F_REQUEST | NLM_F_DUMP; /* gimme all o' 'em */
	nlh->nlmsg_seq = ++ctx->seq;
	struct rtmsg *rtm = mnl_nlmsg_put_extra_header(nlh, sizeof(struct rtmsg));
	rtm->rtm_family = AF_UNSPEC; /* gets both v4 and v6 addrs */
	return run_query(ctx->rt_query_sock, ctx->buf, sizeof(ctx->buf),
					 nlh->nlmsg_len, nlh->nlmsg_seq, route_cb, routes);
}

bool fetch_active_links(struct nwctx *ctx, const struct route_da *routes,
						struct link_da *links)
{
	links->count = 0;
	if (routes->count == 0) return true; /* no internet, no problem */
	struct nlmsghdr *nlh = mnl_nlmsg_put_header(ctx->buf);
	nlh->nlmsg_type = RTM_GETLINK;
	nlh->nlmsg_flags = NLM_F_REQUEST | NLM_F_DUMP; /* gimme all o' 'em */
	nlh->nlmsg_seq = ++ctx->seq;
	struct ifinfomsg *ifi
		= mnl_nlmsg_put_extra_header(nlh, sizeof(struct ifinfomsg));
	ifi->ifi_family = AF_UNSPEC;
	struct rl_bundle bundle = {
		.routes = routes,
		.links = links,
	};
	return run_query(ctx->rt_query_sock, ctx->buf, sizeof(ctx->buf),
					 nlh->nlmsg_len, nlh->nlmsg_seq, link_cb, &bundle);
}

bool fetch_wifi_info(struct nwctx *ctx, struct link_da *links)
{
	if (!ctx->genl_sock || ctx->nl80211_id == 0 || links->count == 0)
		return true;

	struct nlmsghdr *nlh = mnl_nlmsg_put_header(ctx->buf);
	nlh->nlmsg_type = ctx->nl80211_id;
	nlh->nlmsg_flags = NLM_F_REQUEST | NLM_F_DUMP; /* gimme all o' 'em */
	nlh->nlmsg_seq = ++ctx->seq;
	struct genlmsghdr *genlh
		= mnl_nlmsg_put_extra_header(nlh, sizeof(struct genlmsghdr));
	genlh->cmd = NL80211_CMD_GET_INTERFACE;
	genlh->version = 0;
	if (!run_query(ctx->genl_sock, ctx->buf, sizeof(ctx->buf), nlh->nlmsg_len,
				   ctx->seq, wifi_iface_cb, links))
		return false;
	da_foreach(struct link, curr, links)
	{
		if (!curr->is_wifi) continue;
		struct nlmsghdr *nlh = mnl_nlmsg_put_header(ctx->buf);
		nlh->nlmsg_type = ctx->nl80211_id;
		nlh->nlmsg_flags = NLM_F_REQUEST | NLM_F_DUMP;
		nlh->nlmsg_seq = ++ctx->seq;
		struct genlmsghdr *genlh
			= mnl_nlmsg_put_extra_header(nlh, sizeof(struct genlmsghdr));
		genlh->cmd = NL80211_CMD_GET_STATION;
		genlh->version = 0;
		mnl_attr_put_u32(nlh, NL80211_ATTR_IFINDEX, curr->route.ifindex);
		if (!run_query(ctx->genl_sock, ctx->buf, sizeof(ctx->buf),
					   nlh->nlmsg_len, ctx->seq, wifi_station_cb, curr))
			curr->has_rssi = false;
	}
	return true;
}

void drain_events(struct mnl_socket *ev_sock, void *buf, size_t cap)
{
	if (!ev_sock) return;
	while (true) {
		ssize_t n = recv(mnl_socket_get_fd(ev_sock), buf, cap, MSG_DONTWAIT);
		if (n > 0 || (n < 0 && EV_KRNL_DRPD_EVS))
			continue;
		else
			break;
	}
}

void update_rates(struct link_da *links, struct conn_stat_da *prevs, u64 now_ns)
{
	da_foreach(struct link, link, links)
	{
		if (!link->has_stats) continue;
		struct conn_stat *prev;
		if ((prev = find_conn_stat(prevs, link->route.ifindex)) == nullptr) {
			struct conn_stat new = {
				.ifindex = link->route.ifindex,
				.byte = { .rx = link->byte.rx, .tx = link->byte.tx, },
				.ns = now_ns,
			};
			da_append(prevs, new);
			continue;
		}
		if (link->route.ifindex == prev->ifindex) {
			u64 dt_ns = (now_ns - prev->ns);
			if (dt_ns >= MS_TO_NS(250)) {
				u64 dt_rx = u64_sub_or_zero(link->byte.rx, prev->byte.rx);
				u64 dt_tx = u64_sub_or_zero(link->byte.tx, prev->byte.tx);
				prev->rate.rx = ((f64)dt_rx / NS_TO_S((f64)dt_ns));
				prev->rate.tx = ((f64)dt_tx / NS_TO_S((f64)dt_ns));
				prev->byte.rx = link->byte.rx;
				prev->byte.tx = link->byte.tx;
				prev->ns = now_ns;
			}
		}
		link->rate.rx = prev->rate.rx;
		link->rate.tx = prev->rate.tx;
	}
}
