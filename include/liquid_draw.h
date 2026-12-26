/* Liquid effects draw strips of sprites along arcs. Animated noise moves the strips.
   Curves control their opacity over time and with the viewing angle. */

#ifndef LIQUID_DRAW_H
#define LIQUID_DRAW_H

#include "base_definitions.h"

struct s_random_draw;
struct s_random_draw_definition;

/* Each arc starts with zero phases, nine seeds from the game's random sequence and two offsets from 0 to 1,
   one for rotation in turns and one for opacity in seconds. */
void __fastcall liquid_noise_randomize(s_random_draw *draw);

/* A null draw selects shared noise. Positive elapsed time in seconds advances the opacity clock, rotation
   if the period is nonzero and phases with positive rates. Each phase wraps at one cycle and increments
   its seed once even if several cycles elapsed. */
void __stdcall liquid_noise_advance(
	s_random_draw *draw, const s_random_draw_definition *definition, real elapsed);

/* Draws up to eight copies of each arc in the tag queued by liquid_queue_draw, fading with camera distance.
   A liquid index of NONE advances shared noise by 1/30 second per arc drawn. Targeted arcs use the supplied
   endpoint. Other arcs can hit a surface and trigger material effects and sounds. */
void __stdcall liquid_draw(void *payload_data);

#endif
