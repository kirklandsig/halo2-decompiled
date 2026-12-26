/* Scripts can enable automatic door opening and closing independently.
   They can also make a unit's eyes follow the local player's view. */

#ifndef MACHINE_DOOR_AUTOMATION_H
#define MACHINE_DOOR_AUTOMATION_H

#include "base_definitions.h"

void machine_door_set_automatic_opening(long device_index, bool enabled);
void machine_door_set_automatic_closing(long device_index, bool enabled);
void unit_eyes_set_follow_player(long unit_index, bool follow_player);

#endif
