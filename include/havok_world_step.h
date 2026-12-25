/* The game advances the physics world for one tick, then requests late updates for objects whose bodies
   may have moved. */

#ifndef HAVOK_WORLD_STEP_H
#define HAVOK_WORLD_STEP_H

/* The component listener queues bodies that fall asleep during the step. The game requests a late update
   for each one still asleep because the walk through active islands skips it. */
void __fastcall havok_world_step();

#endif
