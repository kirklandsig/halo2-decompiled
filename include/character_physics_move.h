/* One tick of a character's motion and the clearance needed to stand up. */

#ifndef CHARACTER_PHYSICS_MOVE_H
#define CHARACTER_PHYSICS_MOVE_H

struct s_biped_physics_move;
struct s_biped_movement_input;

/* Writes velocity, orientation and animation direction. A matching shape or sphere can stand
   immediately. A new capsule must fit. Some characters also move by one tick of velocity here. */
void __stdcall character_physics_compute_move(
	s_biped_physics_move *move, void *physics, s_biped_movement_input *movement_input);

#endif
