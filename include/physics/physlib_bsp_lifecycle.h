/* Starts and stops the physics simulation for one section of the level (a structure BSP): the world, its
   listeners, the pools of impacts and components, and the bodies of the level and of the objects. */

#ifndef PHYSLIB_BSP_LIFECYCLE_H
#define PHYSLIB_BSP_LIFECYCLE_H

/* Creates the listeners, clears the impact and component pools, creates the world and adds the level and objects. */
void physlib_start_structure_simulation();

/* Removes the object and level bodies, destroys the world and listeners, and shuts the physics library down. It keeps
   g_physlib_cleanup_in_progress set while it runs, so physlib_recover_pending_islands skips recovery. */
void physlib_stop_structure_simulation();

#endif
