/* What the script commands tell the command script that is being run: what its actor looks and aims at,
   follows and fires at, and how it moves (command_script_targeting.cpp). Without a script being run they do
   nothing. */

#ifndef COMMAND_SCRIPT_TARGETING_H
#define COMMAND_SCRIPT_TARGETING_H

#include "base_definitions.h"

void command_script_start_player_follow(real stop_distance, real acquisition_radius, real follow_radius);
void command_script_start_object_follow(long object_index, real stop_distance, real acquisition_radius, real follow_radius);
void command_script_target_point(bool enable, long point_index);
void command_script_target_player(bool enable);
void command_script_target_object(bool enable, long object_index);
void command_script_move_by_heading(real heading_degrees, real distance, real facing_degrees);
void command_script_fire_at_object(bool enable, long object_index);
void command_script_fire_at_point(bool enable, long point_index);
void command_script_set_animation_mode(short index);
void command_script_set_formation(short formation_mode, long ai_index, long start_point_index, long end_point_index);

#endif
