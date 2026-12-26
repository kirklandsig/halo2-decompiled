/* The game advances the physics world for one tick, then requests late updates for objects whose bodies
   may have moved. */

#ifndef HAVOK_WORLD_STEP_H
#define HAVOK_WORLD_STEP_H

/* Do nothing without a physics world. After the step, request updates for bodies on active islands
   and for bodies that fell asleep during the step and are still asleep. */
void __fastcall havok_world_step();

#endif
