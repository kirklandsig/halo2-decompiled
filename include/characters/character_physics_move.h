/* One tick of a character's motion and the clearance needed to stand up. */

#ifndef CHARACTER_PHYSICS_MOVE_H
#define CHARACTER_PHYSICS_MOVE_H

struct s_biped_physics_move;
struct s_biped_movement_input;

/* Computes a character's move for this tick. Writes velocity, orientation and animation direction to move.
   physics points to an s_character_motion_header followed by the state of the current mode.
   If movement_input->requested_shape is set, also finds out whether the character can stand up into that shape and
   sets k_move_can_stand in move->flags if it can. A new capsule must fit. A shape that the body already has,
   a sphere or a transformed sphere needs no clearance test. Any other new shape is refused.
   If the movement definition sets _biped_movement_apply_velocity_bit (character_physics_records.h), the object also
   moves by one tick of velocity here. */
void __stdcall character_physics_compute_move(
	s_biped_physics_move *move, void *physics, s_biped_movement_input *movement_input);

#endif
