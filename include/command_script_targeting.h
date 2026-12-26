/* Orders to follow, aim, fire and move in formation. These calls do nothing without a running command script. */

#ifndef COMMAND_SCRIPT_TARGETING_H
#define COMMAND_SCRIPT_TARGETING_H

#include "base_definitions.h"

/* Seeks the nearest player inside acquisition_radius. The script resumes on finding one.
   Distances are in world units. The actor stops inside stop_distance. After first arrival,
   follow_radius limits how far from that arrival point the actor will seek a new goal. */
void command_script_start_player_follow(real stop_distance, real acquisition_radius, real follow_radius);

/* Follows the object with the weapon lowered. Resumes the script when the object comes within
   acquisition_radius. NONE selects the nearest player instead. */
void command_script_start_object_follow(
	long object_index, real stop_distance, real acquisition_radius, real follow_radius);

/* Enables or disables both look and aim at a packed script point. */
void command_script_target_point(bool enable, long point_index);

/* Looks and aims at the player the current actor picks. Disabling or finding no player clears
   both targets. Without a current actor nothing changes. */
void command_script_target_player(bool enable);

/* Enables or disables both look and aim at the object. */
void command_script_target_object(bool enable, long object_index);

/* Moves the given distance in world units along the heading. Facing within 45 degrees selects
   forward, 135 degrees or more either way selects right. In between, positive selects backward
   and negative selects left. */
void command_script_move_by_heading(real heading_degrees, real distance, real facing_degrees);

/* Sets firing. Enabling with an object sets aim and clears look. Disabling or passing NONE
   leaves both targets unchanged. */
void command_script_fire_at_object(bool enable, long object_index);

/* As for an object, with a packed script point as the aim target. */
void command_script_fire_at_point(bool enable, long point_index);

/* Selects animation mode 0 through 6. Any other index clears the override. */
void command_script_set_animation_mode(short mode_index);

/* Sets formation 0 through 5 between two script points and requests crouching. Ignores other modes. */
void command_script_set_formation(short formation_mode, long ai_index, long start_point_index, long end_point_index);

#endif
