/**
 * SPDX-License-Identifier: AGPL-3.0-only
 * Copyright (C)  2026  The waynet Authors
 */
/* clang-format off */

#include <config.h>

/* The CSS class that will be returned with the output to Waybar. */
constexpr SV connected_class = name("waynet-conn");
constexpr SV disconnected_class = name("waynet-disconn");

constexpr Icon device_icons[DEVICE_TYPE_MAX] = {
	/* Wi-Fi icon to be used*/
	[WIFI] = symbol("󰖩"),
	/* Ethernet icon (RJ45) to be used */
	[ETH] = symbol("󰈀"),
	/* Thunderbolt icon to be used */
	[TB] = symbol(""),
};

/** Metered Connection Icon
 * You can leave it empty instead of '$' (or any other icon or glyph) if you
 * don't wanna see whether a connection is metered or not.
 */
constexpr Icon metered_icon = symbol("$");

/** Signal Bar Icons
 * Ordered from WEAKEST to STRONGEST (0 -> whatever). No upper limit to how many
 * symbols you put here.
 */
constexpr SignalBar bars[] = {
	symbol("____"),
	symbol("▂___"),
	symbol("▂▄__"),
	symbol("▂▄▆_"),
	symbol("▂▄▆█"),
};

/* devices and their names */
/** Network Hardware
 * A list of your device's network hardware like Wi-Fi cards, Ethernet dongles,
 * etc. (aka struct net_device in the kernel's code).
 */
constexpr Device devices[] = {
	{
		/* you can google how to check the name of the devices */
		.device_name = name("enp129s0"),

		/* only used for the icon */
		.type = ETH,

		/* you can omit it if you don't want to change it */
		.replacement_name = name("Ethernet"),

		/* you can omit it, it's assumed to be false if that's the case */
		.metered = false,
	},
	{
		.device_name = name("wlan0"),
		.type = WIFI,
		.replacement_name = name("Wi-Fi"),
		.metered = false,
	},
	{
		.device_name = name("enp128s20f0u1"),
		.type = TB,
		.replacement_name = name("Thunderbolt"),
		.metered = true,
	},
};

/* Wi-Fi networks, and how you want to see them on your waybar */
constexpr WiFi wifi_networks[] = {
	{
		/* the name of the wifi network */
		.network_name = name("A Wi-Fi Network Name"),

		/* what you want to see it as in waybar, you can omit it if you like */
		.replacement_name = name("My Home"),

		/* you can omit it, it's assumed to be false if that's the case */
		.metered = false,
	},
	{
		.network_name = name("My Phone Hotspot"),
		.replacement_name = name("My Hotspot"),
		.metered = true,
	},
};
