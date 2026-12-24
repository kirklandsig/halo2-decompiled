/* MACHINE_DOOR_AUTOMATION.H */

#ifndef MACHINE_DOOR_AUTOMATION_H
#define MACHINE_DOOR_AUTOMATION_H

#include "base_definitions.h"

void machine_door_set_automatic_opening(long device_index, bool flag);
void machine_door_set_automatic_closing(long device_index, bool flag);
void unit_eyes_set_follow_player(long unit_index, bool flag);

#endif
