/* Keeps the screen fade and each local player's camera effects in game state memory. */

#ifndef CAMERA_EFFECTS_MEMORY_H
#define CAMERA_EFFECTS_MEMORY_H

/* Startup reserves one block for the fade, flashes, kicks and shakes. */
void camera_effects_allocate(void);

#endif
