/* Decides how an object is drawn in the current view: its detail level, and the overlay effects for
   shields, camouflage and object functions. */

#ifndef OBJECT_RENDER_SETUP_H
#define OBJECT_RENDER_SETUP_H

#include "base_definitions.h"
#include "layout_checks.h"

struct s_object_render_overlays
{
    long shield_hit_material;
    long camouflage_material;
    long overcharge_material;
    long function_material;
    real shield_hit_strength;
    real camouflage_strength;
    real overcharge_strength;
    real function_strength;
};
CHECK_SIZE(s_object_render_overlays, 0x20);
CHECK_OFFSET(s_object_render_overlays, shield_hit_material, 0x0);
CHECK_OFFSET(s_object_render_overlays, camouflage_material, 0x4);
CHECK_OFFSET(s_object_render_overlays, overcharge_material, 0x8);
CHECK_OFFSET(s_object_render_overlays, function_material, 0xc);
CHECK_OFFSET(s_object_render_overlays, shield_hit_strength, 0x10);
CHECK_OFFSET(s_object_render_overlays, camouflage_strength, 0x14);
CHECK_OFFSET(s_object_render_overlays, overcharge_strength, 0x18);
CHECK_OFFSET(s_object_render_overlays, function_strength, 0x1c);

struct s_object_batch_cache;

struct s_object_render_batch
{
    long handles[4];
    byte unknown10[4];
    long counts[4];
    byte unknown24[4];
    byte totals[4];
    byte unknown2c[4];
    long objects[4];
    byte unknown40[4];
    s_object_batch_cache *caches[4];
    byte unknown54[4];
    long tags[4];
    byte unknown68[4];
    byte per_object[4];
    byte unknown70;
    signed char sections[4][16];
    byte unknownb1[0x162 - 0xb1];
    short count;
    short level;
    short type;
    bool uses_first_person_models;
    byte unknown169[3];
    dword flags;
    s_object_render_overlays overlays;
};

CHECK_LAYOUT(offsetof(s_object_render_batch, sections) == 0x71 &&
    offsetof(s_object_render_batch, count) == 0x162 &&
    offsetof(s_object_render_batch, uses_first_person_models) == 0x168 &&
    offsetof(s_object_render_batch, flags) == 0x16c);
CHECK_OFFSET(s_object_render_batch, overlays, 0x170);
CHECK_SIZE(s_object_render_batch, 0x190);

/* Returns the number of models to draw, or zero when hidden. force bypasses the cached first-person
   models. */
short __fastcall object_render_batch_setup(
	byte *output, long object_index, real distance, long override, bool *cached, bool force,
	signed char *level);

#endif
