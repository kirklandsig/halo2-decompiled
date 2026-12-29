/* The game loop compares the requested display settings with those in use.
   When they differ it sets up the graphics device again. */

#ifndef RENDER_DEVICE_SETTINGS_H
#define RENDER_DEVICE_SETTINGS_H

#include "layout_checks.h"
#include "base_definitions.h"

enum
{
	k_default_flicker_filter_level = 3,
	k_maximum_flicker_filter_level = 5,
};

/* Display options requested by the game loop. */
struct s_render_device_settings
{
	byte depth_format; /* The depth buffer's format. Zero selects the SDK's D3DFMT_D24S8, which keeps depth as a
	   24-bit whole number. Nonzero selects the format numbered one higher, which keeps it as a floating-point number. */
	byte interval_immediate_flag; /* Nonzero adds D3DPRESENT_INTERVAL_IMMEDIATE, the top bit, to presentation intervals 1 and 2. */
	short interval; /* Display immediately (0) or every one or two refreshes. */
	long flicker_filter_level; /* 0 to 5. Out-of-range values select 3. */
	long soft_picture_filter; /* Only the low byte counts. Zero switches the filter off. */
};
CHECK_SIZE(s_render_device_settings, 0xc);

/* The requested settings. The initializer fills them in through data. All other code reads settings.
   The renderer first creates the game device with them. When game time advances, the game loop
   compares them with the active settings and resets the device if they differ.
   Nothing changes them during play. */
struct s_device_setup_storage
{
	union
	{
		byte data[sizeof(s_render_device_settings)];
		s_render_device_settings settings;
	};
};
CHECK_OFFSET(s_device_setup_storage, settings, 0x0);
CHECK_SIZE(s_device_setup_storage, 0xc);

/* The settings in use. render_device_configure copies the requested settings here byte for byte,
   so flags holds the two option bytes. The function stores an invalid interval here as 1 but sends 0
   to the device. The requested settings stay unchanged. */
struct s_runtime_device_configuration
{
	union
	{
		dword packed;
		struct
		{
			word flags; /* Low byte is depth_format, high byte is interval_immediate_flag. */
			short interval;
		};
	};
	long flicker_filter_level;
	long soft_picture_filter;
};
CHECK_SIZE(s_runtime_device_configuration, sizeof(s_render_device_settings));

extern s_device_setup_storage g_device_setup_storage;  /* requested */
extern s_runtime_device_configuration g_runtime_device_configuration;  /* in use */

#endif
