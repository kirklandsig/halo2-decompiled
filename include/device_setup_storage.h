#ifndef DEVICE_SETUP_STORAGE_H
#define DEVICE_SETUP_STORAGE_H

#include <stddef.h>
#include "base_definitions.h"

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
