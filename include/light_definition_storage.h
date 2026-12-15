#ifndef LIGHT_DEFINITION_STORAGE_H
#define LIGHT_DEFINITION_STORAGE_H

#include <stddef.h>
#include "unknown_11c920.h"




struct s_light_definition_defaults
{
    dword flags;
    short kind;
    byte unknown06[0x1a];
    real cone[5];
    byte unknown34[0x24];
    real values58[8];
    long index78, bitmap_index;
    long value80;
    real value84;
    byte unknown88[6];
    short projection_mode;
    long indices90[2];
    real minimum_radius;
    long indices9c[2];
    byte unknowna4[8];
    real valueac;
    byte unknownb0[8];
};

struct s_light_definition_storage
{
    union
    {
        s_light_definition_defaults defaults;
        byte field_0[0xb8];
    };
};

typedef char assert_light_definition_fields[
    offsetof(s_light_definition_defaults, cone) == 0x20 &&
    offsetof(s_light_definition_defaults, projection_mode) == 0x8e &&
    sizeof(s_light_definition_defaults) == 0xb8 ? 1 : -1];

extern s_light_definition_storage g_light_definition_storage;
#define g_47fda0 (g_light_definition_storage.field_0)
typedef char assert_light_definition_offset_0[(offsetof(s_light_definition_storage, field_0) == 0x0) ? 1 : -1];

typedef char assert_light_definition_size[(sizeof(s_light_definition_storage) == 0xb8) ? 1 : -1];

#endif
