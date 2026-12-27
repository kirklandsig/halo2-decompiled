/* One tick of a character's motion and the clearance needed to stand up. */

#ifndef CHARACTER_PHYSICS_MOVE_H
#define CHARACTER_PHYSICS_MOVE_H

struct s_biped_physics_move;
struct s_biped_movement_input;

/* Writes velocity, orientation and animation direction. physics points to an s_character_motion_header
   followed by the state of the current mode. A matching shape, a sphere or a transformed sphere needs no
   standing clearance test. A new capsule must fit.
   Bit 5 of the movement definition's flags also moves the object by one tick of velocity here. */
void __stdcall character_physics_compute_move(
	s_biped_physics_move *move, void *physics, s_biped_movement_input *movement_input);

#endif
