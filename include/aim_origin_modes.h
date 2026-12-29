/* The point that a unit would aim from at a given origin: how a caller asks for it. unit_predict_aim_origin,
   actor_predict_aim_origin and biped_get_aim_origin take one of these modes. */

#ifndef AIM_ORIGIN_MODES_H
#define AIM_ORIGIN_MODES_H

/* Only a living biped on foot can be placed standing or crouching at the origin. Any other unit keeps its pose:
   the point is a part of it as it is now, moved to the origin with the unit. */
enum e_aim_origin_mode
{
	_aim_origin_current = 0,       /* A biped on foot: its eyes as they are, wherever origin is. Others: the eyes. */
	_aim_origin_standing = 1,      /* A biped on foot: its eyes if it stood at origin. Others: the head. */
	_aim_origin_crouching = 2,     /* A biped on foot: its eyes if it crouched at origin. Others: the head. */
	_aim_origin_weapon_offset = 3  /* A biped on foot: origin plus e_aim_origin_offset. Others: the first barrel of
	                                  the weapon, or the head without one. */
};

/* The three distances that _aim_origin_weapon_offset adds to the origin for a biped on foot, in world units. */
enum e_aim_origin_offset
{
	_aim_origin_offset_forward = 0, /* along the forward vector that the caller passes */
	_aim_origin_offset_left = 1,    /* horizontal, to the left of forward */
	_aim_origin_offset_up = 2       /* along world up */
};

#endif
