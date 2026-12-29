/* Script commands to follow a target, look, aim, fire, move along a heading, select an
   animation mode or form up. These calls do nothing without a running command script. */

#ifndef COMMAND_SCRIPT_TARGETING_H
#define COMMAND_SCRIPT_TARGETING_H

#include "base_definitions.h"

/* Orders the actor to follow the nearest player inside acquisition_radius. The script resumes on finding one.
   Distances are in world units. The actor stops inside stop_distance. A new movement goal requires
   the target to be within acquisition_radius of the starting point until the actor first arrives,
   then within follow_radius of that arrival point. */
void command_script_start_player_follow(real stop_distance, real acquisition_radius, real follow_radius);

/* Orders the actor to follow the object. The script resumes when the object comes within
   acquisition_radius. Distances work as for player follow. The call sets the object as the look
   and aim target and requests that the actor face it and lower its weapon. Firing takes precedence.
   These settings persist across orders. NONE starts the player search without changing them. */
void command_script_start_object_follow(
	long object_index, real stop_distance, real acquisition_radius, real follow_radius);

/* Enables or disables both look and aim at a script point. The high 16 bits of a script
   point index select the point set. The low 16 bits select the point within that set. */
void command_script_target_point(bool enable, long point_index);

/* Looks and aims at the nearest player the actor has noticed, including remembered players.
   If the actor knows none, it chooses the nearest by distance between heads. Disabling or finding
   no player clears both targets. Without a current actor nothing changes. */
void command_script_target_player(bool enable);

/* Enables or disables both look and aim at the object. */
void command_script_target_object(bool enable, long object_index);

/* Moves along the heading until the displacement along it exceeds distance in world units.
   Heading runs from the positive x axis toward positive y. Facing is relative to the heading.
   Within 45 degrees the actor faces forward, at 135 degrees or more either way it faces right.
   In between, positive selects backward and negative selects left. */
void command_script_move_by_heading(real heading_degrees, real distance, real facing_degrees);

/* Sets firing. Enabling with an object sets aim and clears look. Disabling or passing NONE
   leaves both targets unchanged. */
void command_script_fire_at_object(bool enable, long object_index);

/* Sets firing. Enabling with a packed script point sets aim at that point and clears
   the look target. Disabling or passing NONE leaves both targets unchanged. */
void command_script_fire_at_point(bool enable, long point_index);

/* Selects animation mode 0 through 6 from g_command_script_animation_mode_table
   in command_script_targeting.cpp. Any other index clears the override. */
void command_script_set_animation_mode(short mode_index);

/* Sets formation 0 through 5 between two script points and requests crouching.
   Mode 0 is a line and mode 5 is a wedge. Modes 1 through 4 allow fire in any direction
   but have no placement rule in actor_behavior_formation.cpp.
   ai_index selects the actors to invite into formation. Other formation modes do nothing. */
void command_script_set_formation(short formation_mode, long ai_index, long start_point_index, long end_point_index);

#endif
