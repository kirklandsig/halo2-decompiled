/* Devices, the objects that are switched on and off and moved (object types 7 to 9: machines, controls and
   light fixtures), and the device groups that drive them. */

#ifndef DEVICES_H
#define DEVICES_H

#include "base_definitions.h"

union vector3f;
struct s_device_type_definition;

/* Sets the value of a group, within 0 to 1, and puts every device in it there at once. */
void __fastcall device_group_snap_value(long group_index, real value);

/* Plays an effect or a sound on a device, whichever kind the given tag is. */
void __fastcall device_play_effect(long object_index, long tag_index);

/* Returns true if the group accepts a new target between 0 and 1. A single-change group can do so once per
   reset. Power changes play effects and position changes mark the device for synchronization. */
bool __stdcall device_group_request_value(long group_index, real value);

/* Asks the group of the device's position (the fields named power) for a value; true if it changed. */
bool __fastcall device_request_position(long device_index, real value);

/* Sets a device's power (the fields named position) at once and asks its power group for the same. */
void __fastcall device_switch_power(long device_index, real value);

/* Puts every group and its devices back to the starting value and lets the group change again. */
void __fastcall device_groups_reset(void);

/* Marks a device and the devices attached to it as moved and wakes them. */
void __stdcall device_mark_moved(long object_index);

/* Sets whether a group may change only once, forgets earlier changes and wakes its devices. */
void __fastcall device_group_set_single_change(long group_index, bool flag);

/* Operation requires a power group target of 1, even if the device is still powering up. Device flag 2, a
   missing position group or a position group that has used its one change prevents operation. */
bool __fastcall device_can_be_operated(long device_index);

/* Tells whether a control can be used by someone looking that way; some work from one side only. */
bool __fastcall control_is_usable_from_direction(long control_index, vector3f const *direction);

/* Passes a unit's touch on to the device when it is a control. */
void __fastcall device_touched_by_unit(long device_index, long unit_index);

/* Puts a named animation on the power channel for a script to run, or goes back to the default one. */
bool __fastcall device_change_power_animation(long device_index, long name);

void __fastcall device_position_motion_start(
	long device_index, real target, real duration, real ramp_up_time, real ramp_down_time,
	bool keep_velocity);
void __fastcall device_power_motion_start(
	long device_index, real target, real duration, real ramp_up_time, real ramp_down_time);

extern s_device_type_definition g_object_type_device;

#endif
