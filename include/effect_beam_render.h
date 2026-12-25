/* Effect beams are flat quads that extend from an effect location along a direction. */

#ifndef EFFECT_BEAM_RENDER_H
#define EFFECT_BEAM_RENDER_H

#include "base_definitions.h"

struct s_effect_beam;
struct transform4x3f;
struct s_effect_beam_render_entry;

/* Queues up to 64 beams per view at the supplied transforms. */
void __fastcall effect_beam_queue_draw(s_effect_beam *beam, real progress, transform4x3f const *matrix);

extern s_effect_beam_render_entry g_effect_beam_queue[64];

#endif
