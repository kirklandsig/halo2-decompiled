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
    byte unknownb0[0x2c];
    /* the light's own shader: its tag group and index, both zero in the start values (no shader), as 0x3a550 reads
       them. verified at 0x47fe7c */
    dword shader_group;
    long shader_index;
};

struct s_light_definition_storage
{
    union
    {
        s_light_definition_defaults defaults;
        byte field_0[0xe4];
    };
};

typedef char assert_light_definition_fields[
    offsetof(s_light_definition_defaults, cone) == 0x20 &&
    offsetof(s_light_definition_defaults, projection_mode) == 0x8e &&
    offsetof(s_light_definition_defaults, shader_group) == 0xdc &&
    sizeof(s_light_definition_defaults) == 0xe4 ? 1 : -1];

extern s_light_definition_storage g_0047fda0;
#define g_47fda0 (g_0047fda0.field_0)
typedef char assert_light_definition_offset_0[(offsetof(s_light_definition_storage, field_0) == 0x0) ? 1 : -1];

typedef char assert_light_definition_size[(sizeof(s_light_definition_storage) == 0xe4) ? 1 : -1];

#endif
