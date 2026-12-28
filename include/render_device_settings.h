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
	byte depth_format; /* Zero selects D24S8. Nonzero selects D24S8 + 1. */
	byte interval_flag; /* Sets the top bit of presentation intervals 1 and 2. */
	short interval; /* Display immediately (0) or every one or two refreshes. */
	long flicker_filter_level; /* 0 to 5. Out-of-range values select 3. */
	long soft_picture_filter; /* Only the low byte counts. Zero switches the filter off. */
};
CHECK_SIZE(s_render_device_settings, 0xc);

/* The game loop compares these bytes with the active settings before resetting the device. */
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

/* The device copies the requested settings with the two option bytes packed into flags.
   It stores an invalid interval as 1 but sends 0 to the device. The requested settings stay unchanged. */
struct s_runtime_device_configuration
{
	union
	{
		dword packed;
		struct
		{
			word flags; /* Low byte is depth_format, high byte is interval_flag. */
			short interval;
		};
	};
	long flicker_filter_level;
	long soft_picture_filter;
};
CHECK_SIZE(s_runtime_device_configuration, sizeof(s_render_device_settings));

extern s_device_setup_storage g_device_setup_storage;
extern s_runtime_device_configuration g_runtime_device_configuration;

#endif
