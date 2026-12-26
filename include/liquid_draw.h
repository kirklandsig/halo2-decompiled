/* Liquid effects draw strips of sprites along arcs. Changing noise moves the strips and varies their opacity. */

#ifndef LIQUID_DRAW_H
#define LIQUID_DRAW_H

#include "base_definitions.h"

struct s_random_draw;
struct s_random_draw_definition;

/* Each arc starts with zero phases, nine seeds from the game's random sequence and two time offsets in the
   range 0 to 1. */
void __fastcall liquid_noise_randomize(s_random_draw *draw);

/* A null draw selects shared noise. Only positive elapsed time in seconds advances the phases. Each phase wraps
   at one cycle and increments its seed once even if several cycles elapsed. */
void __stdcall liquid_noise_advance(
	s_random_draw *draw, const s_random_draw_definition *definition, real elapsed);

/* Draws up to eight copies of each arc in the draw payload, fading with distance. Targeted arcs end at the
   supplied point. Other arcs can hit a surface and trigger material effects and sounds. */
void __stdcall liquid_draw(void *payload_data);

#endif
