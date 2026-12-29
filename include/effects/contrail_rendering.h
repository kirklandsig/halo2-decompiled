/* Queuing contrail ribbons for transparent drawing. A contrail is the trail that a moving object leaves behind. */

#ifndef CONTRAIL_RENDERING_H
#define CONTRAIL_RENDERING_H

#include "base_definitions.h"

/* Queues ribbons with at least two points and a loaded texture. Bit n of mask selects
   ribbons whose e_contrail_mode is n. */
void __stdcall contrails_queue_all_ribbons(dword mask);

#endif
