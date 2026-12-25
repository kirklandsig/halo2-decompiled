// The cached lighting of an object: what was sampled around it, the light it is drawn with now, and the
// record built from that for drawing.
#ifndef OBJECT_LIGHTING_UPDATE_H
#define OBJECT_LIGHTING_UPDATE_H
#include "base_definitions.h"

struct s_object_render_header_view
{
	byte unknown00[8];
	byte *object;
};

// A light sample: a direction, whose length is also used, and two packed colors.
struct s_effect_color_query
{
    real unknown00, unknown04, unknown08;
    dword color_a, color_b;
};
struct s_lighting_record
{
    color3f color0;
    vector3f direction0;
    real length, value1c;
    color3f color1;
    vector3f direction1;
    color3f color2;
    vector3f direction2;
    dword unknown50;
};
// sample_time records the last sampling attempt. update_time records the last frame in which
// the object joined a render batch. Both start at -1. The current light blends toward the target
// sampled at position, or a child can copy its root's light directly.
struct s_object_lighting_cache
{
    short identifier;
    bool valid, initialized;
    long parent;
    dword sample_time, update_time;
    point3f position;
    s_effect_color_query current, target;
    byte unknown44[0x10];
    s_lighting_record lighting;
    byte unknowna8[0x58];
};

/* Higher priority shortens the minimum sampling interval from 61 frames to 4. */
void __fastcall object_render_state_update_lighting(long cache_index, long object_index, real priority);

#endif
