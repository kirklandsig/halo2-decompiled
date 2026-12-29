/* Devices are the machines, controls (switches) and light fixtures of a level. Each follows two device groups, one for
   its power and one for its position, which several devices can share. The calls here give the groups their targets,
   operate a device by touch and let a script drive one device's position or power animation.
   Scripted power leaves the power level unchanged. */

#ifndef DEVICES_H
#define DEVICES_H

#include "layout_checks.h"
#include "base_definitions.h"

/* A bit of the device's own flags (s_device in devices.cpp, which names most of the others). The tick clears it,
   then sets it when a position group update runs with positive speed and acceleration limits, even during
   the opening delay. At rest at the target, only a forced update runs this test. */
#define k_device_can_move_flag 0x100
/* Another of these bits, set when the device moves. machine_tick then rebuilds the machine's pose and clears it. */
#define k_device_moved_bit 2
#define k_device_moved_flag 4
/* A bit of the separate flags that a control keeps after its device data (s_control in devices.cpp). */
#define k_control_usable_from_both_sides_flag 1

// A device group holds one power or position target for all its devices, normally from 0 to 1.
// Devices move toward value. Scenario groups copy their initial value unchecked.
// Private groups start at 0 or 1 according to the device's placement flags.
// A reset restores the initial value clamped to [0, 1].
// devices.cpp names the bits of flags (k_device_group_single_change_flag and the two after it).
struct s_device_group
{
	short salt; /* zero for a free slot, as in every record pool (data_array.h) */
	word flags;
	real value;
	real initial_value;
};
CHECK_SIZE(s_device_group, 0xc);
CHECK_OFFSET(s_device_group, value, 4);
CHECK_OFFSET(s_device_group, initial_value, 8);

#define DEVICE_GROUP_GET(index) (&((s_device_group *)g_device_groups.groups->data)[(index) & k_record_pool_index_mask])

union vector3f;
struct s_device_type_definition;

extern s_device_type_definition g_object_type_device;

/* Sets every member's power or position immediately to the group value clamped to [0, 1].
   Clears the velocity of the power or position it sets. Scripted motion has its own velocity. Ignores NONE.
   A snap bypasses the single-change rule and leaves the group's record of earlier changes intact. */
void __fastcall device_group_snap_value(long group_index, real value);

/* Plays an effect or sound on the device. Ignores NONE and other kinds of tags. */
void __fastcall device_play_effect(long object_index, long tag_index);

/* Returns true if the group accepts a new target after clamping it to [0, 1].
   Returns false for NONE, an unchanged target or a group that has used its one allowed change.
   Power changes play effects. On the host, position changes mark locally owned devices
   for synchronization. */
bool __stdcall device_group_request_value(long group_index, real value);

/* Returns true if the position group accepts the target. Wakes the device even on refusal. Ignores NONE. */
bool __fastcall device_request_position(long device_index, real value);

/* Sets power directly, then asks the power group for the same value.
   Only the group clamps it. Ignores a device_index of NONE. */
void __fastcall device_switch_power(long device_index, real value);

/* Puts every group and its devices back to the starting value and lets the group change again. */
void __fastcall device_groups_reset(void);

/* Walks the object and its descendants, marking each device as moved and waking it with its parents. */
void __stdcall device_mark_moved(long object_index);

/* Sets whether the group can change only once, forgets earlier changes and wakes its devices.
   Ignores NONE. */
void __fastcall device_group_set_single_change(long group_index, bool single_change);

/* Returns true if the device can be operated. The power group must target 1, even if the device
   is still powering up. An inoperable device, a missing position group or a position group
   that has used its one change prevents operation. */
bool __fastcall device_can_be_operated(long device_index);

/* Returns true if the control allows use from the given direction.
   Returns false only for a one-sided control whose facing marker points along that direction
   (positive dot product). */
bool __fastcall control_is_usable_from_direction(long control_index, vector3f const *direction);

/* Passes a unit's touch on to the device when it is a control. */
void __fastcall device_touched_by_unit(long device_index, long unit_index);

/* Returns true and enables scripted power if the named animation starts. On failure, tries the
   default power animation, disables scripted power and returns false.
   Does nothing and returns false without a device and animation state. */
bool __fastcall device_change_power_animation(long device_index, long name);

/* Starts motion toward the target clamped to [0, 1] if a script controls position.
   All times are in seconds.
   Negative times count as zero. Ramp-up takes priority when the ramps exceed duration.
   Start at rest unless keep_velocity is set. A duration below 0.0001 seconds or a change smaller
   than 0.000001 snaps the motion to the target. */
void __fastcall device_position_motion_start(
	long device_index, real target, real duration, real ramp_up_time, real ramp_down_time,
	bool keep_velocity);

/* Starts motion on the power animation if scripted power is enabled.
   Leaves the device's power level unchanged. Uses the same target and timing rules as
   device_position_motion_start and always starts at rest. */
void __fastcall device_power_motion_start(
	long device_index, real target, real duration, real ramp_up_time, real ramp_down_time);

/* Allocate room for 1024 device groups and leave g_device_groups.initialized false. */
void __fastcall device_groups_initialize();

/* Releases the pool and clears g_device_groups.initialized if that flag is set.
   No code in this source sets it to true, so the release never runs. */
void __fastcall device_groups_dispose();

#endif
