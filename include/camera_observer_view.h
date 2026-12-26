/* Gives other code the view of a local player as the camera observer last computed it. */

#ifndef CAMERA_OBSERVER_VIEW_H
#define CAMERA_OBSERVER_VIEW_H

struct s_camera_observer_view;

/* Returns the view of a local player, or 0 if the index is NONE or no level part is loaded. */
s_camera_observer_view *__fastcall camera_observer_player_get_view_state(long user_index);

#endif
