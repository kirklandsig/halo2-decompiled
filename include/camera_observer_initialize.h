/* The start-up callback of the camera observer, which moves the view of each local player. */

#ifndef CAMERA_OBSERVER_INITIALIZE_H
#define CAMERA_OBSERVER_INITIALIZE_H

/* Reserves space for the loaded structure index followed by four local camera cluster indices.
   local_cameras_store_clusters fills them before a save so a player without a unit can load nearby
   geometry. */
void camera_observer_initialize(void);

#endif
