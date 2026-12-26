/* Effect beams are flat quads that extend from an effect location along a direction. */

#ifndef EFFECT_BEAM_RENDER_H
#define EFFECT_BEAM_RENDER_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "particle_properties.h"
#include "real_math_types.h"

/* A beam of an effect event. The six functions change with the progress of the event. yaw and pitch are in degrees. */
struct s_effect_beam
{
	byte unknown00[4];
	long material_tag;
	short location;  /* the marker name in the effect */
	byte unknown0a[2];
	s_tag_data color;
	s_tag_data opacity;
	s_tag_data width;
	s_tag_data length;
	s_tag_data yaw;
	s_tag_data pitch;
};
CHECK_SIZE(s_effect_beam, 0x3c);
CHECK_OFFSET(s_effect_beam, material_tag, 4);
CHECK_OFFSET(s_effect_beam, location, 8);
CHECK_OFFSET(s_effect_beam, color, 0xc);
CHECK_OFFSET(s_effect_beam, opacity, 0x14);
CHECK_OFFSET(s_effect_beam, width, 0x1c);
CHECK_OFFSET(s_effect_beam, length, 0x24);
CHECK_OFFSET(s_effect_beam, yaw, 0x2c);
CHECK_OFFSET(s_effect_beam, pitch, 0x34);

struct transform4x3f;

enum { k_effect_beam_queue_limit = 64 };

/* A beam that is queued for the view. progress is that of its effect event, 0 to 1. The shaders can ask for it. */
struct s_effect_beam_render_entry
{
	s_effect_beam *definition;
	point3f position;
	vector3f forward;
	real progress;
};
CHECK_SIZE(s_effect_beam_render_entry, 0x20);
CHECK_OFFSET(s_effect_beam_render_entry, progress, 0x1c);

/* Queues a beam for the view, if there is room. */
void __fastcall effect_beam_queue_draw(s_effect_beam *definition, real progress, transform4x3f const *matrix);

extern s_effect_beam_render_entry g_effect_beam_queue[k_effect_beam_queue_limit];

#endif
