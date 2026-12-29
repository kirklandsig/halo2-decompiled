/* Three views of a simulation island, one for each part of a physics step.
   An island is a group of bodies that the solver handles together. The world checks active islands
   for contacts. The active list can change before the next pass, which puts islands to sleep or advances their bodies.
   All three classes start where c_physlib_simulation_island starts, so the world casts between them. */

#ifndef PHYSLIB_ISLAND_STEP_H
#define PHYSLIB_ISLAND_STEP_H

#include "layout_checks.h"

struct s_physlib_narrow_phase_settings;
struct s_physlib_narrow_phase_pair;

/* Views the island's overlapping pairs to find their contacts. Start at physlib_island_detect_collisions.
   It runs the broad phase, which finds overlapping pairs, and then a narrow phase, which tests them
   for contacts. The world selects the narrow phase. physlib_narrow_phase_search_pairs searches for the
   time of contact, and physlib_narrow_phase_collide_pairs tests the current poses. */
class c_physlib_island_collision_detection
{
public:
	char unknown0[0x20];
	s_physlib_narrow_phase_settings *world;
	char unknown24[0x68 - 0x24];
	s_physlib_narrow_phase_pair *pairs;
	long pair_count;

	void physlib_broad_phase_sweep_island(void const *broadphase, void const *input);
	void physlib_narrow_phase_search_pairs(void const *input);
	void physlib_narrow_phase_collide_pairs(void const *input);
	void physlib_island_detect_collisions(void const *broadphase, void const *input);
};
CHECK_OFFSET(c_physlib_island_collision_detection, pairs, 0x68);

struct s_physlib_deactivation_periods;
struct s_physlib_deactivation_entity;

/* The answer of a sleep test: true if the body, or the whole island, can go to sleep. */
struct s_physlib_deactivation_vote
{
	char value;

	s_physlib_deactivation_vote() {}
	s_physlib_deactivation_vote(bool value_) : value((char)value_) {}
};
CHECK_SIZE(s_physlib_deactivation_vote, 1);

/* Views the island's sleep timers. The strict and relaxed sleep tests check each body against separate
   motion limits and have their own timers in seconds. physlib_island_can_deactivate advances both timers
   by the step. Each test is due when its timer exceeds its period. The strict test takes precedence.
   The island can sleep after one unanimous relaxed vote or six unanimous strict votes.
   successful_strict_check_count counts the first five strict successes. A failed vote leaves it unchanged. */
class c_physlib_island_deactivation_timers
{
public:
	char unknown0[0x20];
	s_physlib_deactivation_periods const *world;
	char unknown24[8];
	char successful_strict_check_count;
	char unknown2d[7];
	float strict_elapsed_seconds;
	float relaxed_elapsed_seconds;
	s_physlib_deactivation_entity **bodies;
	long body_count;

	s_physlib_deactivation_vote physlib_island_can_deactivate(float const *step_seconds);
};
CHECK_OFFSET(c_physlib_island_deactivation_timers, strict_elapsed_seconds, 0x34);
CHECK_OFFSET(c_physlib_island_deactivation_timers, bodies, 0x3c);

class c_physlib_integrated_action;
struct s_physlib_integration_world;
struct s_physlib_integrated_entity;
struct s_physlib_island_step_input;

struct s_physlib_integrated_actions
{
	c_physlib_integrated_action **data;
	long size;
	long capacity_and_flags;

	c_physlib_integrated_action **begin() { return data; }
	c_physlib_integrated_action **end() { return data + size; }
};

/* Views the island's bodies, actions and constraints to advance the bodies by one step.
   An action applies a per-step effect to bodies. Actions run before the bodies move, even when
   the island has no constraints. */
class c_physlib_island_integrator
{
public:
	char unknown0[0x20];
	s_physlib_integration_world *world;
	char unknown24[0x3c - 0x24];
	s_physlib_integrated_entity **bodies;
	long body_count;
	char unknown44[0x4c - 0x44];
	s_physlib_integrated_actions actions;
	long constraints; /* Address of the island's array of constraint pointers. */
	long constraint_count;

	void physlib_island_integrate(s_physlib_island_step_input *step);
};
CHECK_OFFSET(c_physlib_island_integrator, bodies, 0x3c);
CHECK_OFFSET(c_physlib_island_integrator, actions, 0x4c);
CHECK_OFFSET(c_physlib_island_integrator, constraints, 0x58);

#endif
