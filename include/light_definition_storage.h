/* Object shadows share a light definition. For each object, object_shadow_render adjusts
   the width and the near and far distances of the light to fit the object's bounds. */

#ifndef LIGHT_DEFINITION_STORAGE_H
#define LIGHT_DEFINITION_STORAGE_H

#include <stddef.h>
#include "base_definitions.h"

struct s_light_definition_defaults
{
    dword flags;
    short kind;
    byte unknown06[0x1a];
    /* The cone stores width, height relative to width, angle in radians, then near and far distances. */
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
    /* The tag group and index start at zero, so light_apply_shader_constants skips the light's own shader. */
    dword shader_tag;
    long shader_index;
};

struct s_light_definition_storage
{
    union
    {
        s_light_definition_defaults defaults;
        byte data[0xe4];
    };
};

typedef char assert_light_definition_fields[
    offsetof(s_light_definition_defaults, cone) == 0x20 &&
    offsetof(s_light_definition_defaults, projection_mode) == 0x8e &&
    offsetof(s_light_definition_defaults, shader_tag) == 0xdc &&
    sizeof(s_light_definition_defaults) == 0xe4 ? 1 : -1];

extern s_light_definition_storage g_light_definition_storage;
typedef char assert_light_definition_offset_0[(offsetof(s_light_definition_storage, data) == 0x0) ? 1 : -1];

typedef char assert_light_definition_size[(sizeof(s_light_definition_storage) == 0xe4) ? 1 : -1];

#endif
