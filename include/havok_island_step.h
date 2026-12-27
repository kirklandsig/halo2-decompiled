/* Each active island checks for contacts and then either goes to sleep or advances its bodies. */

#ifndef HAVOK_ISLAND_STEP_H
#define HAVOK_ISLAND_STEP_H

#include "layout_checks.h"

struct s_havok_narrow_phase_settings;
struct s_havok_narrow_phase_pair;

class c_havok_island_collision_detection
{
public:
	char unknown0[0x20];
	s_havok_narrow_phase_settings *world;
	char unknown24[0x68 - 0x24];
	s_havok_narrow_phase_pair *pairs;
	long pair_count;

	void havok_broad_phase_sweep_island(void const *broadphase, void const *input);
	void havok_narrow_phase_search_pairs(void const *input);
	void havok_narrow_phase_collide_pairs(void const *input);
	void havok_island_detect_collisions(void const *broadphase, void const *input);
};
CHECK_OFFSET(c_havok_island_collision_detection, pairs, 0x68);

struct s_havok_deactivation_periods;
struct s_havok_deactivation_entity;

struct s_havok_deactivation_vote
{
	char value;

	s_havok_deactivation_vote() {}
	s_havok_deactivation_vote(bool value_) : value((char)value_) {}
};
CHECK_SIZE(s_havok_deactivation_vote, 1);

/* Views the island's sleep timers. The strict and relaxed sleep tests check each body against separate
   motion limits and have their own timers in seconds. A true vote means the island can go to sleep. */
class c_havok_island_deactivation_timers
{
public:
	char unknown0[0x20];
	s_havok_deactivation_periods const *settings;
	char unknown24[8];
	char successful_strict_check_count;
	char unknown2d[7];
	float strict_elapsed_seconds;
	float relaxed_elapsed_seconds;
	s_havok_deactivation_entity **entries;
	long count;

	s_havok_deactivation_vote havok_island_can_deactivate(float const *step_seconds);
};
CHECK_OFFSET(c_havok_island_deactivation_timers, strict_elapsed_seconds, 0x34);
CHECK_OFFSET(c_havok_island_deactivation_timers, entries, 0x3c);

class c_havok_integrated_action;
struct s_havok_integration_world;
struct s_havok_integrated_entity;
struct s_havok_island_step_input;

struct s_havok_integrated_actions
{
	c_havok_integrated_action **data;
	long size;
	long capacity_and_flags;

	c_havok_integrated_action **begin() { return data; }
	c_havok_integrated_action **end() { return data + size; }
};

/* Actions run before the bodies move, even when the island has no constraints. */
class c_havok_island_integrator
{
public:
	char unknown0[0x20];
	s_havok_integration_world *world;
	char unknown24[0x3c - 0x24];
	s_havok_integrated_entity **bodies;
	long body_count;
	char unknown44[0x4c - 0x44];
	s_havok_integrated_actions actions;
	long constraints;
	long constraint_count;

	void havok_island_integrate(s_havok_island_step_input *step);
};
CHECK_OFFSET(c_havok_island_integrator, bodies, 0x3c);
CHECK_OFFSET(c_havok_island_integrator, actions, 0x4c);
CHECK_OFFSET(c_havok_island_integrator, constraints, 0x58);

#endif
