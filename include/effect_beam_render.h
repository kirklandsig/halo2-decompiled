/* Effect beams are flat quads that extend from an effect location along a direction. */

#ifndef EFFECT_BEAM_RENDER_H
#define EFFECT_BEAM_RENDER_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "particle_properties.h"

/* Each beam of an effect event has six curves driven by the progress of the event. */
struct s_effect_beam
{
	byte unknown00[4];
	long material_tag;
	short location;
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
struct s_effect_beam_render_entry;

/* Queues up to 64 beams per view at the supplied transforms. */
void __fastcall effect_beam_queue_draw(s_effect_beam *definition, real progress, transform4x3f const *matrix);

extern s_effect_beam_render_entry g_effect_beam_queue[64];

#endif
