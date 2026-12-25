/* Liquid effects appear as strips of sprites along an arc. */

#ifndef LIQUID_DRAW_H
#define LIQUID_DRAW_H

#include "base_definitions.h"

struct s_random_draw;
struct s_random_draw_definition;

/* Each arc starts with zero phases, nine seeds from the game's random sequence and two time offsets in the
   range 0 to 1. */
void __fastcall liquid_noise_randomize(s_random_draw *draw);

/* A null draw selects the shared noise state. Each phase wraps at one cycle and advances its seed just
   once, even when the elapsed time in seconds spans several cycles. */
void __stdcall liquid_noise_advance(
	s_random_draw *draw, const s_random_draw_definition *definition, real elapsed);

/* The renderer draws up to eight copies of each arc and fades them with distance from the camera. A
   collision can shorten an arc and trigger the sounds and effects for the surface it hits. */
void __stdcall liquid_draw(void *payload_data);

#endif
