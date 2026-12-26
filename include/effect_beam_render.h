/* Effect beams are flat quads that extend from an effect location along a direction. */

#ifndef EFFECT_BEAM_RENDER_H
#define EFFECT_BEAM_RENDER_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "particle_properties.h"
#include "real_math_types.h"

enum { k_effect_beam_queue_limit = 64 };

/* Each beam in an effect event has six curves evaluated at the current fraction of the event. */
struct s_effect_beam
{
	byte unknown00[4];
	long material_tag;  /* NONE skips the beam */
	short location;  /* index into the effect's lists of marker locations */
	byte unknown0a[2];
	s_tag_data color;
	s_tag_data opacity;
	s_tag_data width;  /* full width across the beam in world units */
	s_tag_data length;  /* world units along the beam */
	s_tag_data yaw;  /* degrees */
	s_tag_data pitch;  /* degrees */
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

extern s_effect_beam_render_entry g_effect_beam_queue[k_effect_beam_queue_limit];

/* Starts at the marker's position and turns its forward vector by the beam's yaw and pitch.
   Queues the material's transparent and other passes unless the material is NONE or the queue is full. */
void __fastcall effect_beam_queue_draw(s_effect_beam *definition, real progress, transform4x3f const *matrix);

#endif
