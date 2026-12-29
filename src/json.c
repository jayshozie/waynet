/**
 * SPDX-License-Identifier: AGPL-3.0-only
 * Copyright (C)  2026  The waynet Authors
 */

#include <nob.h>

#include <ascii.h>
#include <config.h>
#include <defs.h>
#include <json.h>
#include <net.h>

static void sb_append_json_str(SB *out, const char *s, size_t len)
{
	u8 c;
	for (u64 i = 0; i < len; i++) {
		c = s[i];
		switch (c) {
		case ASCII_NUL: /* we skip null bytes if they exist */
			break;
		case ASCII_DOUBLE_QUOTE:
			sb_appendf(out, "\\\"");
			break;
		case ASCII_BACKSLASH:
			sb_appendf(out, "\\\\");
			break;
		case ASCII_LF:
			sb_appendf(out, "\\n");
			break;
		case ASCII_CR:
			sb_appendf(out, "\\r");
			break;
		case ASCII_HT:
			sb_appendf(out, "\\t");
			break;
		default:
			if (c < ASCII_SPACE)
				sb_appendf(out, "\\u00%02X", c);
			else
				sb_appendf(out, "%c", c);
			break;
		}
	}
}

static void sb_append_rate_json(SB *out, f64 bps)
{
	f64 val = 0.0;
	char *unit = nullptr;
	if (bps < KIB_IN_BYTES_D) {
		val = bps;
		unit = "B/s";
	} else if (bps < MIB_IN_BYTES_D) {
		val = bps / KIB_IN_BYTES_D;
		unit = "KiB/s";
	} else if (bps < GIB_IN_BYTES_D) {
		val = bps / MIB_IN_BYTES_D;
		unit = "MiB/s";
	} else if (bps < TIB_IN_BYTES_D) {
		val = bps / GIB_IN_BYTES_D;
		unit = "GiB/s";
	} else {
		val = bps / TIB_IN_BYTES_D;
		unit = "TiB/s";
	}
	char buf[(1 << 10)];
	snprintf(buf, sizeof(buf), "%.2f %s", val, unit);
	sb_appendf(out, "%-12s", buf);
}

/* user configuration */
#include <config.c>
/* DO NOT REMOVE, avoids possible collisions */
#undef name
#undef symbol

/* we don't limit how many bars the user puts, we have to get the total number
 * of unique bars, calculate where the dbm falls, append that one. */
static void sb_append_rssi_bars_json(SB *out, i8 dbm)
{
	u16 bar_count = countof(bars);
	if (bar_count == 0) {
		return;
	} else if (bar_count == 1) {
		sb_append_json_str(out, bars[0].items, bars[0].count);
		return;
	}

	i32 dbmc = CLAMP(dbm, RSSI_MIN, RSSI_MAX);
	i32 span = RSSI_MAX - RSSI_MIN;
	i32 offset = dbmc - RSSI_MIN;
	i32 idx = (offset * (bar_count - 1) + (span / 2)) / span;

	sb_append_json_str(out, bars[idx].items, bars[idx].count);
}

static inline void sb_append_json_space(SB *out)
{
	sb_appendf(out, " ");
}

static inline void sb_append_json_newline(SB *out)
{
	sb_appendf(out, "\\n");
}

static bool is_better_link(const struct link *cand, const struct link *best)
{
	/* non-tunnel beats tunnel */
	if (cand->is_tunnel != best->is_tunnel) return !(cand->is_tunnel);
	/* ipv6 over ipv4 */
	if (cand->route.v6.has != best->route.v6.has) return (cand->route.v6.has);
	/* lower ipv6 metric over higher ipv6 metric */
	if (cand->route.v6.has && cand->route.v6.metric != best->route.v6.metric)
		return (cand->route.v6.metric < best->route.v6.metric);
	/* ipv4 over no ipv4 */
	if (cand->route.v4.has != best->route.v4.has) return (cand->route.v4.has);
	/* lower ipv4 metric over higher ipv4 metric */
	if (cand->route.v4.has && cand->route.v4.metric != best->route.v4.metric)
		return (cand->route.v4.metric < best->route.v4.metric);
	return (cand->route.ifindex < best->route.ifindex);
}

struct link_meta {
	SV icon;
	Device_Type type;
	SV name;
	bool metered;
};

static void sb_append_link_badge(SB *out, const struct link *link,
								 struct link_meta meta)
{
	/* icon */
	sb_append_json_str(out, meta.icon.items, meta.icon.count);
	sb_append_json_space(out);
	sb_append_json_space(out);
	/* display name */
	sb_append_json_str(out, meta.name.items, meta.name.count);
	if (meta.metered && metered_icon.count != 0) {
		/* metered icon */
		sb_append_json_space(out);
		sb_append_json_str(out, metered_icon.items, metered_icon.count);
	}
	if (link->is_wifi && link->has_rssi) {
		/* rssi bars */
		sb_append_json_space(out);
		sb_append_json_space(out);
		sb_append_rssi_bars_json(out, link->rssi_dbm);
	}
}

static void sb_append_rates(SB *out, f64 rx_rate, f64 tx_rate)
{
	/* active rx/tx rates */
	sb_appendf(out, "  ");
	sb_append_rate_json(out, rx_rate);
	sb_appendf(out, "|    ");
	sb_append_rate_json(out, tx_rate);
}

static struct link_meta resolve_link(const struct link *link)
{
	SV ifname = sv_from_cstr(link->ifname);
	SV ssid = sv_from_parts(link->ssid, link->ssid_len);

	struct link_meta meta = {
		.icon = link->is_wifi ? device_icons[WIFI] : device_icons[ETH],
		.type = link->is_wifi ? WIFI : ETH,
		.name = ifname,
		.metered = false,
	};

	/* handle devices */
	for (u64 i = 0; i < countof(devices); i++) {
		Device dev = devices[i];
		if (sv_eq(ifname, dev.device_name)) {
			meta.icon = device_icons[dev.type];
			meta.metered = dev.metered;
			if (dev.replacement_name.count > 0)
				meta.name = dev.replacement_name;
			meta.type = dev.type;
			break;
		}
	}
	/* handle wifi networks */
	if (link->is_wifi) {
		meta.name = (ssid.count > 0) ? ssid : SVLIT("HIDDEN");
		for (u64 i = 0; i < countof(wifi_networks); i++) {
			WiFi net = wifi_networks[i];
			if (sv_eq(ssid, net.network_name)) {
				if (net.replacement_name.count > 0)
					meta.name = net.replacement_name;
				meta.metered = meta.metered || net.metered;
				meta.type = WIFI;
				break;
			}
		}
	}
	return meta;
}

static const struct link *pick_best(const struct link_da *links,
									Device_Type type)
{
	if (!links || links->count == 0) return nullptr;
	const struct link *best = nullptr;
	da_foreach(struct link, cand, links)
	{
		if (resolve_link(cand).type != type) continue;
		if (best == nullptr || is_better_link(cand, best)) best = cand;
	}
	return best;
}

static void ins_sort_links(struct link_da *links)
{
	if (!links || links->count < 2) return;

	for (u64 i = 1; i < links->count; i++) {
		const struct link key = links->items[i];
		u64 j = i;
		while (j > 0 && is_better_link(&key, &links->items[j - 1])) {
			links->items[j] = links->items[j - 1];
			j--;
		}
		links->items[j] = key;
	}
}

static void sum_bar_rates(const struct link_da *links, f64 *rx_rate,
						  f64 *tx_rate)
{
	if (!links) return;
	f64 rx[2] = {};
	f64 tx[2] = {};
	bool all_tun = true;
	da_foreach(struct link, link, links)
	{
		bool tun = link->is_tunnel;
		rx[tun] += link->rate.rx;
		tx[tun] += link->rate.tx;
		all_tun &= tun;
	}
	*rx_rate = rx[all_tun];
	*tx_rate = tx[all_tun];
}

/** TODO: Refactor code-repetition
 */
static bool sb_append_json_tooltip(SB *out, struct link_da *links)
{
	bool has_wifi = false, has_eth = false, has_tb = false;
	da_foreach(struct link, link, links)
	{
		switch (resolve_link(link).type) {
		case WIFI:
			has_wifi = true;
			break;
		case ETH:
			has_eth = true;
			break;
		case TB:
			has_tb = true;
			break;
		default:
			break;
		}
	}

	f64 rx_rate = 0.0, tx_rate = 0.0;
	sum_bar_rates(links, &rx_rate, &tx_rate);

	if ((has_wifi + has_eth + has_tb) >= 2) {
		sb_append_rates(out, rx_rate, tx_rate);
		sb_append_json_newline(out);
		sb_append_json_newline(out);
	}

	if (has_wifi) {
		/* WiFi */
		sb_appendf(out, "WiFi");
		sb_append_json_newline(out);
		sb_appendf(out, "----");
		sb_append_json_newline(out);
		bool wrote_row = false;
		da_foreach(struct link, link, links)
		{
			struct link_meta meta = resolve_link(link);
			if (meta.type != WIFI) continue;
			if (wrote_row) sb_append_json_newline(out);
			sb_append_link_badge(out, link, meta);
			sb_append_json_space(out);
			sb_append_json_space(out);
			sb_append_json_space(out);
			sb_append_rates(out, link->rate.rx, link->rate.tx);
			wrote_row = true;
		}
		if (has_eth || has_tb) {
			sb_append_json_newline(out);
			sb_append_json_newline(out);
		}
	}
	if (has_eth) {
		/* ETH */
		sb_appendf(out, "Ethernet");
		sb_append_json_newline(out);
		sb_appendf(out, "--------");
		sb_append_json_newline(out);
		bool wrote_row = false;
		da_foreach(struct link, link, links)
		{
			struct link_meta meta = resolve_link(link);
			if (meta.type != ETH) continue;
			if (wrote_row) sb_append_json_newline(out);
			sb_append_link_badge(out, link, meta);
			sb_append_json_space(out);
			sb_append_json_space(out);
			sb_append_json_space(out);
			sb_append_rates(out, link->rate.rx, link->rate.tx);
			wrote_row = true;
		}
		if (has_tb) {
			sb_append_json_newline(out);
			sb_append_json_newline(out);
		}
	}
	if (has_tb) {
		/* TB */
		sb_appendf(out, "Thunderbolt");
		sb_append_json_newline(out);
		sb_appendf(out, "-----------");
		sb_append_json_newline(out);
		bool wrote_row = false;
		da_foreach(struct link, link, links)
		{
			struct link_meta meta = resolve_link(link);
			if (meta.type != TB) continue;
			if (wrote_row) sb_append_json_newline(out);
			sb_append_link_badge(out, link, meta);
			sb_append_json_space(out);
			sb_append_json_space(out);
			sb_append_json_space(out);
			sb_append_rates(out, link->rate.rx, link->rate.tx);
			wrote_row = true;
		}
	}
	return true;
}

void build_json(SB *out, struct link_da *links)
{
	if (!out) return;
	out->count = 0;

	/* user's offline */
	if (!links || links->count == 0) {
		sb_appendf(
			out,
			"{\"text\": \"OFFLINE\", \"tooltip\": \"Disconnected.\" , \"class\": \"");
		sb_append_json_str(out, disconnected_class.items,
						   disconnected_class.count);
		sb_appendf(out, "\"}\n");
		return;
	}
	ins_sort_links(links);
	/** TODO: Decide on summed-rates on the bar, or give an option in the
	 * config.
	 */
	/* user's online */
	const struct link *bests[DEVICE_TYPE_MAX] = {};
	bests[WIFI] = pick_best(links, WIFI);
	bests[ETH] = pick_best(links, ETH);
	bests[TB] = pick_best(links, TB);

	/* "text" FIELD */
	sb_appendf(out, "{\"text\": \"");
	bool wrote = false;
	for (u64 i = 0; i < DEVICE_TYPE_MAX; i++) {
		if (bests[i]) {
			if (wrote) sb_appendf(out, "   |   ");
			sb_append_link_badge(out, bests[i], resolve_link(bests[i]));
			wrote = true;
		}
	}
	sb_appendf(out, "\", ");
	/* "text" FIELD */

	/* "tooltip" FIELD */
	sb_appendf(out, "\"tooltip\": \"");
	sb_append_json_tooltip(out, links);
	sb_appendf(out, "\", ");
	/* "tooltip" FIELD */

	/* "class" FIELD */
	sb_appendf(out, "\"class\": \"");
	sb_append_json_str(out, connected_class.items, connected_class.count);
	sb_appendf(out, "\"}\n");
	/* "class" FIELD */
}
