/* What can happen to a surface: the events for which a material effects tag lists its sounds and effects. */

#ifndef MATERIAL_EFFECT_EVENTS_H
#define MATERIAL_EFFECT_EVENTS_H

/* Each value is an index into s_material_effects_definition::events. material_effects_play and
   material_effects_select_tags take one as event_index, biped_play_footstep_effect takes one of the footsteps.
   The three hit events stand for the impact sound size of the object, from 0 (smallest) to 2 (largest).
   When two objects meet, the smaller sound size wins. A particle always uses size 0. A biped that smashes an
   obstacle always uses size 1. Sliding uses the sound of rolling, and also its effect if the tag has none for
   sliding. */
enum e_material_effect_event
{
	/* The steps of a biped */
	_material_effect_footstep_slow = 0,
	_material_effect_footstep_normal = 1,
	_material_effect_footstep_slide = 2,
	_material_effect_footstep_turn = 3,
	_material_effect_footstep_jump = 4,
	_material_effect_footstep_land = 5,
	_material_effect_footstep_boost = 6,
	_footstep_effect_for_animation_event_10 = 7, /* Nothing in the source shows what animation event 10 marks. */
	_material_effect_unknown_8 = 8, /* Nothing in the source plays this one or the next. */
	_material_effect_unknown_9 = 9,

	/* Contacts of an object with a surface or another object */
	_material_effect_impact_size_0 = 10,
	_material_effect_impact_size_1 = 11,
	_material_effect_impact_size_2 = 12,
	_material_effect_sliding = 13,
	_material_effect_rolling = 14,

	/* What a projectile does when it hits. e_projectile_effect_slot in projectiles.cpp has the same six events
	   under the names of the responses. A hit with a melee weapon uses the first event too. */
	_material_effect_detonate = 15,
	_material_effect_projectile_remove = 16, /* It vanishes. */
	_material_effect_penetrate = 17, /* It passes through. */
	_material_effect_attach = 18, /* It sticks. */
	_material_effect_reflect = 19, /* It bounces. */
	_material_effect_alternate_bounce = 20  /* a bounce with minimum damage afterward, or vanishing like a bounce */
};

#endif
