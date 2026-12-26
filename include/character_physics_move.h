/* Computes the next move of a character from its physics state and input: the code of the current mode
   sets the velocity, then a change of the collision shape is allowed if the new shape fits. */

#ifndef CHARACTER_PHYSICS_MOVE_H
#define CHARACTER_PHYSICS_MOVE_H

struct s_biped_physics_move;
struct s_biped_movement_input;

/* Computes velocity and orientation and checks whether the requested collision shape fits. */
void __stdcall character_physics_compute_move(
	s_biped_physics_move *move, void *physics, s_biped_movement_input *movement_input);

#endif
