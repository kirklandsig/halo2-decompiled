/* The ways to ask for the point that a unit would aim from if it stood somewhere else, at an origin that the caller
   names. unit_predict_aim_origin, actor_predict_aim_origin and biped_get_aim_origin take one of these modes. */

#ifndef AIM_ORIGIN_MODES_H
#define AIM_ORIGIN_MODES_H

/* A biped on foot here is alive and unattached. biped_get_aim_origin treats all bipeds that way.
   Others shift the point from the unit's position to the origin. A biped on a vehicle uses the
   vehicle's ground point if available. */
enum e_aim_origin_mode
{
	_aim_origin_current = 0,       /* A biped on foot: its eyes where it is now, wherever origin is. Others: the eyes. */
	_aim_origin_standing = 1,      /* A biped on foot: its eyes if it stood at origin. Others: the head. */
	_aim_origin_crouching = 2,     /* A biped on foot: its eyes if it crouched at origin. Others: the head. */
	_aim_origin_weapon_offset = 3  /* A biped on foot: origin plus the given offsets. Others: the first barrel of
	                                  the weapon, or else the head. */
};

/* Indices of the three distances in world units for _aim_origin_weapon_offset on foot. */
enum e_aim_origin_offset
{
	_aim_origin_offset_forward = 0, /* along the forward vector that the caller passes */
	_aim_origin_offset_left = 1,    /* horizontal, to the left of forward, shorter the steeper forward points */
	_aim_origin_offset_up = 2       /* along world up */
};

#endif
