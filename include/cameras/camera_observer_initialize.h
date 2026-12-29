/* The start-up callback of the camera observer, which moves the view of each local player. */

#ifndef CAMERA_OBSERVER_INITIALIZE_H
#define CAMERA_OBSERVER_INITIALIZE_H

/* Reserves saved game state for the local camera locations and stores its address in
   g_camera_observer_saved_clusters. The loaded structure (level part) index comes first, followed by
   four camera cluster indices. A cluster is a room-sized visibility region.
   local_cameras_store_clusters records the indices before a save unless the old clusters are to be kept.
   In the same structure, a player who has spawned but has no unit can request resources near the saved
   camera cluster. */
void camera_observer_initialize(void);

#endif
