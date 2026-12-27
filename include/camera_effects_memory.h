/* Keeps the screen fade and each local player's camera effects in game state memory. */

#ifndef CAMERA_EFFECTS_MEMORY_H
#define CAMERA_EFFECTS_MEMORY_H

/* Reserves one block of game state memory for the fade, flashes, kicks and shakes at startup.
   Stores its address in g_camera_effects_globals. */
void camera_effects_allocate(void);

#endif
