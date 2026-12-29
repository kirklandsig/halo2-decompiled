/* Gives other code the view of a local player as the camera observer last computed it. */

#ifndef CAMERA_OBSERVER_VIEW_H
#define CAMERA_OBSERVER_VIEW_H

struct s_camera_observer_view;

/* Returns the observer's own view record for a local slot, even if no player is assigned to it.
   Returns NULL for NONE or when no level part (structure) is loaded. Other indices must be valid
   local slots. */
s_camera_observer_view *__fastcall camera_observer_player_get_view_state(long user_index);

#endif
