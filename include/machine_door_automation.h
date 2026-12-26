/* Scripts can enable automatic door opening and closing independently.
   They can also make a unit's eyes follow the local player's view. */

#ifndef MACHINE_DOOR_AUTOMATION_H
#define MACHINE_DOOR_AUTOMATION_H

#include "base_definitions.h"

/* Enables or disables checks for nearby units and wakes the machine and its parents. Ignores non-machines. */
void machine_door_set_automatic_opening(long device_index, bool enabled);

/* Allows or prevents automatic closing after the door opens fully. Wakes the machine and its parents and
   ignores non-machines. */
void machine_door_set_automatic_closing(long device_index, bool enabled);

/* Enables tracking of the first active local player's camera if both eye nodes exist. Otherwise clears
   the request. An explicit eye target takes precedence over the camera. */
void unit_eyes_set_follow_player(long unit_index, bool follow_player);

#endif
