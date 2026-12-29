#ifndef CONFIG_H
#define CONFIG_H
/**
 * SPDX-License-Identifier: AGPL-3.0-only
 * Copyright (C)  2026  The waynet Authors
 */

#include <defs.h>
/* clang-format off */

typedef enum device_type : u16 {
	WIFI, /* WiFi                */
	ETH,  /* Ethernet (RJ45)     */
	TB,   /* Thunderbolt (USB-C) */

	DT_SENTINEL
} Device_Type;

#define DEVICE_TYPE_MAX ((u16)DT_SENTINEL)

typedef SV Icon;
typedef SV SignalBar;
#define name(s) SVLIT(s)
#define symbol(s) SVLIT(s)

typedef struct wifi {
	bool metered;

	SV network_name;
	SV replacement_name;
} WiFi;

typedef struct device {
	bool metered;
	Device_Type type;

	SV device_name;
	SV replacement_name;
} Device;

#endif /* CONFIG_H */
