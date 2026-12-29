/* Scripts can enable automatic door opening and closing independently. */

#ifndef MACHINE_DOOR_AUTOMATION_H
#define MACHINE_DOOR_AUTOMATION_H

#include "base_definitions.h"

/* Enables or disables checks for nearby units, which open the door. Wakes the machine and its parents if it is asleep
   (skipped by the object updates). Ignores objects that are not machines. */
void machine_door_set_automatic_opening(long device_index, bool enabled);

/* Allows or prevents automatic closing after the door opens fully. Wakes the machine and its parents if it is asleep.
   Ignores objects that are not machines. */
void machine_door_set_automatic_closing(long device_index, bool enabled);

#endif
