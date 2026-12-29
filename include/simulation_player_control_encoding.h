/* Network messages pack player controls, aim targets and motion into a bit stream. Object definitions travel as their
   place in the scenario's sorted list. object_steer_towards_placement writes no message: it computes the velocities that
   bring an object closer to a reported placement. */

#ifndef SIMULATION_PLAYER_CONTROL_ENCODING_H
#define SIMULATION_PLAYER_CONTROL_ENCODING_H

/* The widths of the numbers in bits, those of a position for each coordinate. */
enum
{
	k_scenario_definition_index_bits = 9,
	k_motion_position_bits = 16,
	k_linear_speed_bits = 10,
	k_angular_speed_bits = 8
};

/* The speeds that the messages can hold: linear in world units and angular in radians per second. */
#define k_motion_minimum_speed 0.03f
#define k_motion_maximum_speed 350.0f
#define k_motion_maximum_angular_speed 30.0f

struct s_bitstream;
struct s_player_object_motion;
struct s_entity_aim_target;
struct s_simulation_control_packet;
union point3f;
union vector3f;

/* The scenario's sorted list of the definitions that messages can name. */
struct s_scenario_definition_list
{
	unsigned char loaded_scenario_bytes[0x3d8]; /* s_loaded_scenario in globals.h */
	long definition_count;
	long *definition_indices;
};

/* Writes the definition's index in the scenario's sorted list plus one in 9 bits. Zero means the
   definition is absent or missing from the list. */
void __fastcall scenario_definition_index_encode(long definition_index, s_bitstream *stream);

/* Reads the motion and returns true if the entity identifier differs from NONE, the world position
   and velocities are finite, and the axes are perpendicular unit vectors.
   The reader does not check whether the stream ran out. */
bool __fastcall simulation_read_player_motion(s_bitstream *stream, s_player_object_motion *state);

/* Reads the optional aim target and returns true if it is absent or its identifier differs from NONE.
   An absent target leaves both strengths at zero and the entity and marker at NONE.
   The reader does not look up the entity. The 10 index bits and 4 salt bits cannot form the all-ones value NONE. */
bool __fastcall simulation_read_aim_target(s_bitstream *stream, s_entity_aim_target *state);

/* Writes a bit for whether there is an aim target, then the target. It must have an entity. The console sends any positive
   strength. The PC also sends a target with two zero strengths, which serves only shots that track it. It omits other
   targets unless a strength exceeds half a quantization step. */
void __fastcall simulation_write_aim_target(s_entity_aim_target const *state, s_bitstream *stream);

/* Writes the entity, world pose and velocities. Caps linear speed at 350 world units per second and angular speed
   at 30 radians per second. A speed below 0.03 in either range reads back as zero. */
void __fastcall simulation_write_player_motion(s_bitstream *stream, s_player_object_motion const *state);

/* Reads the controls and returns true if the input and any aim report pass their checks.
   The input check rejects an invalid facing, movement, buttons, weapon slot or zoom level, and the same weapon slot
   selected for both hands. The reader does not check whether the stream ran out. */
bool __fastcall simulation_read_player_control(s_bitstream *stream, s_simulation_control_packet *state);

/* Writes a player's or actor's facing, movement, buttons, weapon choices and aim target to a bit stream, in the order
   in which simulation_read_player_control reads them. */
void __fastcall simulation_write_player_control(s_bitstream *stream, s_simulation_control_packet const *state);

/* Steers toward the desired world pose by adding at most 0.05 world units per second to the linear
   velocity and 1 radian per second to the angular velocity. Writes both results without moving the object. */
void __fastcall object_steer_towards_placement(
	long object_index, point3f const *position, vector3f const *forward, vector3f const *up,
	vector3f const *linear_velocity, vector3f const *angular_velocity, vector3f *linear_result,
	vector3f *angular_result);

#endif
