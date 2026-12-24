/* The settings of the display: those asked for (g_device_setup_storage) and those the graphics device was
   last set up with (g_runtime_device_configuration). The game loop sets the device up again when they
   differ. */

#ifndef DEVICE_SETUP_STORAGE_H
#define DEVICE_SETUP_STORAGE_H

#include <stddef.h>
#include "base_definitions.h"

/* interval: the screen refreshes for each frame, 1 or 2, or 0 to show a frame at once. quality is the level
   of the flicker filter, 0 to 5, and extra switches the soft display filter. */
struct s_render_device_settings
{
    byte depth_format, interval_flag;
    short interval;
    long quality, extra;
};

struct s_device_setup_storage
{
    union
    {
        byte data[0xc];
        s_render_device_settings settings;
    };
};

extern s_device_setup_storage g_device_setup_storage;
typedef char assert_device_setup_offset_0[(offsetof(s_device_setup_storage, settings) == 0x0) ? 1 : -1];

typedef char assert_device_setup_size[(sizeof(s_device_setup_storage) == 0xc) ? 1 : -1];

/* the same settings; the low byte of flags is depth_format and the high byte interval_flag */
struct s_runtime_device_configuration
{
    union
    {
        dword packed;
        struct { word flags; short interval; };
    };
    long quality, extra;
};
extern s_runtime_device_configuration g_runtime_device_configuration;
typedef char assert_runtime_device_configuration_size[(sizeof(s_runtime_device_configuration) == 12) ? 1 : -1];

#endif
