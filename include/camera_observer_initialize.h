/* The start-up callback of the camera observer, which moves the view of each local player. */

#ifndef CAMERA_OBSERVER_INITIALIZE_H
#define CAMERA_OBSERVER_INITIALIZE_H

/* Reserves saved game state for the loaded structure (level part) index followed by four local camera
   cluster (room-sized visibility region) indices. local_cameras_store_clusters records them before a
   save unless the old clusters are to be kept. In the same structure, a player who has spawned but has
   no unit can request nearby resources. */
void camera_observer_initialize(void);

#endif
