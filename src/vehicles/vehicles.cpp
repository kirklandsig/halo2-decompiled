// @flags /O2 /Ob1 /arch:SSE /Gr
// The vehicle object type creates and places vehicles and updates their controls, physics and animations.
// It also turns an overturned vehicle upright, runs the rolls and loops of flying vehicles, starts the engine wash
// and ground spray effects, supplies model inputs, sets and clears actors' seat reservations and scales the effect
// of gravity. It finds the ground below a vehicle, checks its brakes and identifies vehicles that block a checkpoint.
// Start at vehicle_on_simulation_tick. It reads the controls and calls the drive for the vehicle's type: differential
// (a speed for each side, as with tracks), wheels, hover, skating (gliding on hover points with varying grip) or
// flight. g_object_type_vehicle at the end lists the callbacks through which the game reaches this file.
// The tag holds the settings shared by vehicles of one kind. A marker is a named
// position and orientation on the model. A contact represents a wheel or another friction point.
// Hover points support the vehicle above the ground. The ground effects use rays from markers.
// Model inputs are named values such as wheel spin that the game reads through vehicle_query_function_value.

#include "angles.h"
#include "tag_groups.h"
#include "tag_links.h"
#include "collision_flags.h"
#include "object_kinds.h"
#include "unit_request_dispatch.h"
#include "string_handles.h"
#include "base_definitions.h"
#include "model_tag.h"
#include "vehicle_ground_forces.h"
#include "physlib_contact_queries.h"
#include "object_script_values.h"
#include "game_loop.h"
#include "x87_round.h"
#include "player_datum.h"
#include "globals.h"
#include "data_array.h"
#include "real_math_types.h"
#include "bit_vector.h"
#include "vector_products.h"
#include "matrix_transform.h"
#include "normalize3d.h"
#include "vector2f_normalize.h"
#include "vector2f_products.h"
#include "matrix_products.h"
#include "animation_playback_sampling.h"
#include "animation_state.h"
#include "physlib_components.h"
#include "effects.h"
#include "object_markers.h"
#include "object_iterator.h"
#include "physics_globals.h"
#include "vehicle_ray.h"
#include "sound_listener_math.h"
#include <math.h>
#include <string.h>
#include "layout_checks.h"

#include "vehicles.h"
#include "record_pool.h"
#include "unit_object_type.h"
#include "unit_record.h"
#include "unit_animation_control.h"
#include "object_memory_and_update.h"
#include "unit_eye_position.h"
#include "object_attachment.h"
#include "unit_accessors.h"
#include "object_queries.h"
#include "object_velocity_change.h"
#include "physlib_bsp_surface_shapes.h"
#include "game_time.h"
#include "random_numbers.h"
#include "physlib_phantom_forces.h"
#include "vehicle_contact_bounds.h"
#include "object_transforms.h"
#include "physlib_vehicle_query_bounds.h"
#include "object_regions.h"
#include "vehicle_physics_setup.h"
#include "vehicle_physics_step.h"
#include "damage.h"
#include "unit_request_ticks.h"
#include "animation_graph_lookups.h"
#include "physlib_component_removal.h"
#include "physlib_component_insertion.h"
#include "collision_queries.h"
#include "collision_result.h"
#include "simulation_entity_create.h"
#include "pathfinding_surfaces.h"
#include "vector_basis_and_quaternion.h"
#include "matrix4x3.h"
#include "view_projection_and_weather.h"
#include "vector_magnitudes.h"
#include "real_math_validity.h"
#include "effect_instances.h"
#include "hs_game_evaluators.h"
#include "real_quantization.h"
#include "sound_play_requests.h"
#include "unit_action_status.h"
#include "game_subsystem_callbacks.h"
#include "vehicle_trick_start.h"
#include "game_engine_defaults.h"
#include "object_base_type.h"
#include "physlib_bounded_ray.h"
#include "value_limits.h"
#include "float_rounding.h"
#include "object_dispatch.h"

#ifndef FLAG
#define FLAG(bit) (1 << (bit))
#endif

#ifndef SET_FLAG
#define SET_FLAG(flags, bit, value) ((value) ? ((flags) |= FLAG(bit)) : ((flags) &= ~FLAG(bit)))
#endif

enum
{
	// The vehicle types that the level's flight limits hold in.
	k_vehicle_flight_bounds_mask = (1 << _vehicle_kind_hover) | (1 << _vehicle_flight)
};

enum
{
	// s_vehicle::trick, for flying vehicles
	_vehicle_no_trick = 0,
	_vehicle_roll_left = 1,
	_vehicle_roll_right = 2,
	_vehicle_loop = 3,
	// s_vehicle::flip_mode. unit_object_type.h has the _flip directions.
	_vehicle_not_flipping = 0,
	// s_vehicle::gear and pending_gear. The gear is NONE in neutral.
	_reverse_gear = 0,
	_first_forward_gear = 1,
	k_no_pending_gear = 0xfe
};

enum
{
	// driving_flags, by the names of s_vehicle_driving_flags. Bit 6 is _vehicle_flipping_bit in unit_object_type.h.
	_vehicle_fast_regions_bit = 0,
	_vehicle_masked_fast_regions_bit = 1,
	_vehicle_fixed_motion_bit = 2,
	_vehicle_braking_bit = 3,
	_vehicle_boosting_bit = 4,
	_vehicle_handbrake_bit = 5,
	_vehicle_tracks_root_bit = 7,
	_vehicle_update_suspension_bit = 8,
	_vehicle_reversing_bit = 9,
	k_update_suspension_high_byte_mask = 1 << (_vehicle_update_suspension_bit - 8),
	// Bits 5 and 4 of damage_flags. Damage stages set them in damage.cpp.
	k_skating_half_acceleration = 0x20,
	k_skating_reduced_acceleration = 0x10
};

enum
{
	// rigid_body_flags. A phantom is a volume that exerts forces on the bodies inside it.
	_vehicle_body_at_rest_bit = 8,
	_vehicle_phantom_open_bit = 10,
	_vehicle_has_phantom_bit = 12,
	// input_buttons. A driver brakes with the button that makes a player on foot jump.
	k_vehicle_crouch_button = 1,
	k_vehicle_brake_button = 2,
	k_vehicle_turn_boost_button = 0x1000,
	k_vehicle_phantom_power_button = 0x2000,
	// flags of a friction point, a hover point and a model region
	_contact_steers_with_input_bit = 2,
	_contact_steers_against_input_bit = 3,
	_hover_wobble_by_damage_bit = 0,
	_region_fast_bit = 0,
	// object_flags
	k_water_speed_object_flags = (1 << _object_underwater_bit) | (1 << 2)  /* the meaning of bit 2 is unknown */
};

enum
{
	k_damage_region_size_shift = 3,  /* s_object_region_state takes 1 << 3 bytes */
	k_vehicle_counter_max = 0xff,
	k_vehicle_counter_before_none = 0xfe,  /* 0xff is NONE in a byte */
	k_vehicle_idle_ticks_max = 0x7e,
	k_suspension_sample_period = 4,  /* ticks between two rays of the same suspension animation */
	k_suspension_full = 0xff,
	k_wash_marker_capacity = 16,
	k_vehicle_callback_count = 29
};

#define k_all_vehicle_regions 0xffffffff

// Places in s_vehicle::driving_overlays. An overlay adds a motion to the base pose, such as the spin of a wheel.
enum
{
	_overlay_steering = 0,
	_overlay_lateral_speed = 1,
	_overlay_requested_speed = 2,
	_overlay_forward_speed = 3,
	_overlay_wheel_spin = 4,
	_overlay_braked_wheel_spin = 5,
	k_driving_overlay_count
};

// Each overlay stores the graph index and clip index of a c_animation_in_graph.
enum { k_vehicle_overlay_index_count = 2 };

// String handles (string_handles.h) of the overlays and of the markers for ground effects. A handle is a number that
// stands for a name in the tags, with the length of the name in its high byte. The comments give the names.
enum
{
	_animation_vehicle_steering = 0x8000078,  /* "steering" */
	_animation_vehicle_lateral_speed = 0x4000079,  /* "roll" */
	_animation_vehicle_requested_speed = 0x800007a,  /* "throttle" */
	_animation_vehicle_forward_speed = 0x800007b,  /* "velocity" */
	_animation_vehicle_wheel_spin = 0xc00007d,  /* "ground_speed" */
	_animation_vehicle_braked_wheel_spin = 0x110005c9,  /* "ground_speed_rear" */
	_marker_wash_primary = 0xf0000bb,  /* "hover_thrusters" */
	_marker_wash_secondary = 0xd0000bc,  /* "jet_thrusters" */
	_marker_spray_reflection = 0x80000ba  /* "midpoint" */
};

// The limits that vehicle_get_control_limit looks up. Speed, slide and steering without a side take the larger one.
enum
{
	_limit_forward = 0,
	_limit_reverse = 1,
	_limit_speed = 2,
	_limit_left_slide = 3,
	_limit_right_slide = 4,
	_limit_slide = 5,
	_limit_left_steering = 6,
	_limit_right_steering = 7,
	_limit_steering = 8
};

// String handles of the model inputs that vehicle_query_function_value answers, with their names in the tags.
// The two turn inputs give the same magnitude over the left and the right limit, whichever way the vehicle turns.
// The four wheel spin inputs share one spin. The four wheel speed inputs give the magnitude of the requested
// speed as a fraction of the larger speed limit, capped at 1. They give zero if that limit is at most 0.001.
enum
{
	_vehicle_function_turn_magnitude_by_left_limit = 0xa00001a,  /* "slide_left" */
	_vehicle_function_turn_magnitude_by_right_limit = 0xb00001b,  /* "slide_right" */
	_vehicle_function_turn_and_engine = 0xb000713,  /* "tread_grind" */
	_vehicle_function_requested_speed = 0xe00057a,  /* "speed_absolute" */
	_vehicle_function_requested_forward = 0xd00057b,  /* "speed_forward" */
	_vehicle_function_requested_reverse = 0xe00057c,  /* "speed_backward" */
	_vehicle_function_requested_slide = 0xe00057d,  /* "slide_absolute" */
	_vehicle_function_drive_or_slide = 0x1300057e,  /* "speed_slide_maximum" */
	_vehicle_function_steering = 0xd00057f,  /* "turn_absolute" */
	_vehicle_function_brakes = 0x4000580,  /* "jump" */
	_vehicle_function_speed = 0xc000582,  /* "velocity_air" */
	_vehicle_function_water_speed = 0xe000583,  /* "velocity_water" */
	_vehicle_function_contact_speed = 0xf000584,  /* "velocity_ground" */
	_vehicle_function_forward_speed = 0x10000585,  /* "velocity_forward" */
	_vehicle_function_side_speed = 0xd000586,  /* "velocity_left" */
	_vehicle_function_vertical_speed = 0xb000587,  /* "velocity_up" */
	_vehicle_function_left_spin = 0x13000588,  /* "left_tread_position" */
	_vehicle_function_right_spin = 0x14000589,  /* "right_tread_position" */
	_vehicle_function_speed_minus_steering = 0x1300058a,  /* "left_tread_velocity" */
	_vehicle_function_speed_plus_steering = 0x1400058b,  /* "right_tread_velocity" */
	_vehicle_function_back_left_wheel_spin = 0x1700058e,  /* "back_left_tire_position" */
	_vehicle_function_front_left_wheel_spin = 0x1800058c,  /* "front_left_tire_position" */
	_vehicle_function_back_right_wheel_spin = 0x1800058f,  /* "back_right_tire_position" */
	_vehicle_function_front_right_wheel_spin = 0x1900058d,  /* "front_right_tire_position" */
	_vehicle_function_back_left_wheel_speed = 0x17000592,  /* "back_left_tire_velocity" */
	_vehicle_function_front_left_wheel_speed = 0x18000590,  /* "front_left_tire_velocity" */
	_vehicle_function_back_right_wheel_speed = 0x18000593,  /* "back_right_tire_velocity" */
	_vehicle_function_front_right_wheel_speed = 0x19000591,  /* "front_right_tire_velocity" */
	_vehicle_function_off_axis_speed_squared = 0x10000594,  /* "wingtip_contrail" */
	_vehicle_function_turn_rate = 0x6000595,  /* "thrust" */
	_vehicle_function_lift = 0x5000596,  /* "hover" */
	_vehicle_function_engine = 0xb000597,  /* "engine_hack" */
	_vehicle_function_powered_engine = 0xc0005a5,  /* "engine_power" */
	_vehicle_function_engine_speed = 0xa000598,  /* "engine_rpm" */
	_vehicle_function_speed_turn_above_threshold = 0x14000599,  /* "wingtip_contrail_new" */
	_vehicle_function_hover_compression = 0xd00059a  /* "mean_antigrav" */
};

// The angles here are in radians and the turn rates in radians per second.
#define k_heading_radians_per_degree 0.017453292384743690
#define k_reverse_input_angle 1.9198622f  /* 110 degrees */
#define k_reversing_flag_input_squared 0.09f  /* 0.3 squared */
#define k_inverse_vehicle_eighth_turn 1.2732395f
#define k_inverse_vehicle_right_angle 0.63661975f
#define k_hover_turn_limit 2.0943952f  /* 120 degrees per second */
#define k_hover_turn_scale 0.95492965f  /* the reciprocal of 60 degrees, the error that calls for the full limit */
#define k_skating_slope_scale 2.3149807f  /* the reciprocal of 24.75 degrees, the steepest slope that counts */
#define k_skating_blended_yaw_acceleration 4.712389f
#define k_skating_tilt_input_scale 1.3962634f
#define k_skating_level_scale 3.4906585f
#define k_skating_brake_pitch_scale 5.2359877f
#define k_flight_pitch_limit 0.5890486f  /* 33.75 degrees */
#define k_inverse_flight_pitch_limit 1.6976527f
#define k_flight_turn_scale 0.31830987f  /* the reciprocal of half a turn */
#define k_two_full_turns 12.566371f
#define k_loop_angle_min 2.5132742f  /* 144 degrees */
#define k_loop_angle_max 3.7699113f  /* 216 degrees */
#define k_roll_left_angle_min 0.08726646f  /* 5 degrees */
#define k_roll_right_angle_max 6.195919f  /* 355 degrees */
#define k_roll_lead_angle 0.19634955f  /* 11.25 degrees */
#define k_roll_sweep_angle 6.086836f  /* 348.75 degrees */
#define k_engine_wash_cone_radians 0.2617994f  /* 15 degrees */
#define k_parking_speed_squared 3.0625f  /* 1.75 units per second, squared */
#define k_engine_load_rate 45.454544f  /* per second */
#define k_spray_cone_radians 15.0f  /* not degrees, see vehicle_emit_ground_spray */
#define k_flip_timeout_seconds 2.0f
#define k_brake_hold_seconds 0.5f
#define k_unmanned_gear_seconds 1.0f
#define k_gear_shift_seconds 0.05f
#define k_parking_delay_seconds 0.45f
#define k_parking_brake_rate 1.25f
#define k_checkpoint_radius_squared 100.0f  /* ten units, squared */
#define k_suspension_sound_threshold 0.3f
#define k_suspension_sound_scale 1.6666667f
#define k_suspension_byte_max 255.0f

#define k_flip_upright_threshold 0.9f
#define k_flip_strength 0.3
#define k_flip_rate_scale 2.0f
#define k_vehicle_control_cutoff 0.05f
#define k_vehicle_control_decay_rate 10.0f
#define k_vehicle_minimum_contact_compression 0.001f
#define k_flight_boundary_return_rate 6.0f
#define k_flight_boundary_damping 0.30000001192092896

#define k_vehicle_ground_probe_height 0.4f
#define k_vehicle_ground_probe_length 2.0f

#define k_vehicle_alignment_threshold 0.0001f
#define k_engine_curve_epsilon 0.001f
#define k_engine_minimum_curve_span 0.0001f
#define k_engine_neutral_speed_fraction 0.25f
#define k_engine_load_speed_lower_limit -0.5f
#define k_engine_load_speed_limit 1.5f
#define k_engine_minimum_speed_fraction 0.05f
#define k_engine_maximum_speed_fraction 1.3f
#define k_engine_neutral_speed_decay 0.95f

#define k_vehicle_limit_epsilon 0.001f
#define k_wheel_spin_minimum_period 0.001f

#define k_hover_idle_brake_fraction 0.1f
#define k_hover_torque_gain_scale 15.0f
#define k_hover_slide_bank_scale 0.25f
#define k_hover_slide_bank_threshold 0.075f

#define k_skating_inversion_limit 0.2f
#define k_skating_slope_speed_fraction 0.33f
#define k_skating_brake_speed_scale 0.8f
#define k_skating_turn_loss_per_tick 0.05f
#define k_skating_turn_loss_limit 0.98f
#define k_skating_damaged_acceleration_scale 0.9f
#define k_skating_counterturn_scale 14.0f
#define k_skating_minimum_tilt_scale 0.3f
#define k_skating_maximum_tilt_scale 2.5f
#define k_skating_brake_lift 3.6000001f
#define k_skating_air_brake_push 1.8000001f
#define k_skating_air_brake_lift 0.90000004f
#define k_skating_minimum_grip_scale 0.4f
#define k_skating_grip_step 0.1f

#define k_trick_throttle_threshold 0.75f
#define k_trick_steering_threshold 0.7f
#define k_vehicle_idle_input_threshold 0.001f
#define k_wash_ray_length_scale 6.0f
#define k_wash_ray_base_length 2.0f

#define k_vehicle_off_axis_speed_limit 0.3f
#define k_vehicle_airborne_blend_rate 0.2f
#define k_vehicle_speed_turn_threshold 0.15f
#define k_vehicle_gripping_gravity_scale 0.45f

#define k_flight_idle_lift_reduction 0.2f
#define k_flight_drift_band_scale 2.0f
#define k_flight_drift_threshold 0.001f
#define k_flight_slide_bank_scale 0.7f
#define k_flight_turn_rise_scale 0.2f
#define k_flight_turn_minimum_rise 0.01f
#define k_flight_turn_maximum_rise 0.05f
#define k_flight_turn_fall_scale 0.05f
#define k_flight_turn_minimum_fall 0.005f
#define k_flight_inversion_limit 0.075f

/* The commands that drive the vehicle. They approach the driver's input at the tag's rates, so they can lag behind it,
   and they decay while damage disables the vehicle. Speed is forward or reverse, turn is sideways
   or turning speed, and steering is in radians. On vehicles that can boost, a roll sets turn directly. */
struct s_vehicle_controls
{
	real speed;
	real turn;
	real steering_angle;
};

/* The fields of s_vehicle from driving_flags through turn_rate_fraction in groups: flags and tick counters, then
   controls, wheels and grip. Only vehicle_update_skating_physics reads them so, to match the original's code.
   The traction fraction shares storage with lift_speed. */
struct s_vehicle_status
{
	word flags;
	byte idle_ticks;
	byte inverted_contact_ticks;
	byte airborne_ticks;
	byte flip_mode;
	byte flip_ticks;
	byte contact_ticks;
	byte trick;
	byte trick_ticks;
	word damage_flags;
};

/* The grip of a skating vehicle ranges from 0 to 1. See the end of vehicle_update_skating_physics. */
struct s_vehicle_traction
{
	real fraction;
	real turn_rate_fraction;
};

struct s_vehicle_motion_state
{
	s_vehicle_controls controls;
	real wheel_spin;
	real braked_wheel_spin;
	real left_wheel_spin;
	real right_wheel_spin;
	s_vehicle_traction traction;
};

struct s_vehicle_skating_state
{
	s_vehicle_status status;
	s_vehicle_motion_state motion;
};

// The full record of a vehicle. The part before driving_flags has the layout of s_unit_record, which begins with
// s_object_common_datum. s_vehicle_record in unit_record.h is the short record for
// other files. Driver and gunner power change between 0 and 1 over the seat's transition time, or immediately
// if that time is zero or negative. Gunner power rises only with a gunner other than the driver. A controlled unit,
// for example one that a script or a recording moves, gains driver power without a driver. Body depletion cuts power
// even with riders aboard. movement_input is s_unit_record::throttle.
struct s_vehicle
{
	long definition_index;
	dword object_flags;
	byte unknown008[4];
	long next_sibling_index;
	long first_child_index;
	long parent_index;
	byte unknown018[0x30 - 0x18];
	point3f bounds_center;
	byte unknown03c[0x64 - 0x3c];
	point3f position;
	vector3f forward;
	vector3f up;
	vector3f linear_velocity;
	vector3f angular_velocity;
	byte unknown0a0[0xaa - 0xa0];
	byte object_type;
	byte unknown0ab[0xb4 - 0xab];
	long physlib_component_index;
	long platform_index;
	long last_active_time;
	word rigid_body_flags;
	byte unknown0c2[0x10a - 0xc2];
	byte vitality_flags;
	byte unknown10b[0x116 - 0x10b];
	short node_matrices_offset;
	short region_permutations_size;
	short region_permutations_offset;
	short attachments_size;
	short attachments_offset;
	short region_states_size;
	short region_states_offset;
	short change_colors_size;
	short change_colors_offset;
	short animation_state_size;
	short animation_state_offset;
	long actor_index;
	long actor_slot_index;
	dword state_flags;
	byte unknown138[0x148 - 0x138];
	dword input_buttons;
	long stance_name;
	vector3f facing_goal;
	byte unknown15c[0x1b0 - 0x15c];
	union
	{
		vector3f movement_input;
		struct
		{
			real throttle;
			real steering;
			real lift_input;
		};
	};
	byte unknown1bc[0x248 - 0x1bc];
	long driver_index;
	byte unknown24c[0x25c - 0x24c];
	real driver_power;
	real gunner_power;
	byte unknown264[0x288 - 0x264];
	real smoothed_ride_acceleration[k_real_axis_count];
	byte unknown294[0x2c4 - 0x294];
	real crouch;
	byte unknown2c8[0x334 - 0x2c8];
	real boost_cycle_time; /* Seconds. Counts up during a boost, then down through recovery and cooldown. */
	real boost_cooldown_time;
	short animation_control_size;
	short animation_control_offset;
	short dialogue_size;
	short dialogue_offset;
	short actions_size;
	short actions_offset;
	union
	{
		struct
		{
			word driving_flags;
			byte idle_ticks;
			byte inverted_contact_ticks;
			byte airborne_ticks;
			byte flip_mode;
			byte flip_ticks;
			byte contact_ticks;
			byte trick;
			byte trick_ticks;
			word damage_flags;
			union
			{
				struct
				{
					real speed;
					real turn;
					real steering_angle;
				};
				s_vehicle_controls controls;
			};
			real wheel_spin;
			real braked_wheel_spin;
			real left_wheel_spin;
			real right_wheel_spin;
			real lift_speed;
			real turn_rate_fraction;
		};
		s_vehicle_skating_state skating;
	};
	real engine_angular_velocity;
	real load_torque;
	real engine_load;
	byte brake_ticks;
	byte shift_ticks;
	byte time_in_gear_ticks;
	byte upshift_ticks;
	byte downshift_ticks;
	byte unknown389[2];
	char gear;
	char pending_gear;
	byte unknown38d;
	/* One bit per friction point, set while it slides or misses the ground. A reset clears all of them.
	   The physics step writes the unsigned word in s_vehicle_record. */
	short contact_flags;
	// Each array packs one byte per suspension animation. The samples are what the last rays measured. The pose shows
	// the compression, which moves halfway to the sample each tick, or all the way in the last update at rest.
	// Markers off node zero set the target compression to zero and keep the last ray sample.
	long suspension_samples[k_vehicle_suspension_words];
	long suspension_compression[k_vehicle_suspension_words];
	long squad_index;
	long next_squad_vehicle_index;
	long starting_location_name;
	long script_query_value; /* hs_vehicle_get_script_value (script command 622) returns this value or zero for NONE. */
	long script_reserved_seats;
	long actor_reserved_seats;
	long ground_query_time;
	long ground_surface_index;
	long ground_sector_index;
	long unused_ground_index; /* Only cleared. The corresponding biped field holds the geometry instance. */
	long ground_object_index;
	long ground_bsp_key;
	point3f support_position;
	real root_speed;
	real root_throttle;
	point3f previous_root_position;
	vector3f root_displacement;
	real average_hover_compression;
	long animation_graph_index;
	// Index pairs store the graph and clip without running animation constructors.
	short driving_overlays[k_driving_overlay_count * k_vehicle_overlay_index_count];
	short acceleration_overlays[k_real_axis_count][k_vehicle_overlay_index_count];
};

CHECK_SIZE(s_vehicle, 0x428);
CHECK_OFFSET(s_vehicle, node_matrices_offset, 0x116);
CHECK_OFFSET(s_vehicle, movement_input, 0x1b0);
CHECK_OFFSET(s_vehicle, driving_flags, 0x348);
CHECK_OFFSET(s_vehicle, lift_speed, 0x370);
CHECK_OFFSET(s_vehicle, contact_flags, 0x38e);
CHECK_OFFSET(s_vehicle, acceleration_overlays, 0x41c);

/* A vehicle's entry in g_object_headers. The full record is s_object_header_datum in object_datum.h. */
struct s_vehicle_header
{
	byte identifier_bytes[2];
	byte flags;
	byte type;
	byte cluster_and_size_bytes[4];
	s_vehicle *vehicle;
};

#define VEHICLE_GET(index) (((s_vehicle_header *)g_object_headers->data)[(index) & k_object_pool_index_mask].vehicle)
#define VEHICLE_HEADER_GET(index) (&((s_vehicle_header *)g_object_headers->data)[(index) & k_object_pool_index_mask])
#define VEHICLE_OVERLAY(vehicle, index) \
	(*(c_animation_in_graph *)&(vehicle)->driving_overlays[(index) * k_vehicle_overlay_index_count])
#define VEHICLE_ACCELERATION_OVERLAY(vehicle, index) (*(c_animation_in_graph *)(vehicle)->acceleration_overlays[index])
#define VEHICLE_DEFINITION_GET(vehicle) ((s_vehicle_tag_definition *)g_tag_instances[(vehicle)->definition_index & k_tag_index_mask].bytes)

// These records name the bits of the vehicle and tag flags. The fields stay whole numbers for the updates, and the
// casts give the view by bits: a dword for the definition and unit flags, a word for the driving and body flags.
// The vitality field here is only a byte, which holds both of the bits named below.

// Each prevent-sleep bit lets one control keep the physics awake. A selected gear counts as drive even at zero
// commanded speed. The driver and gunner bits go by power, which can outlast the rider.
struct s_vehicle_definition_bits
{
	dword drive_prevents_sleep : 1;
	dword steering_prevents_sleep : 1;
	dword driver_prevents_sleep : 1;
	dword gunner_prevents_sleep : 1;
	dword brakes_on_reverse : 1;
	dword slide_prevents_sleep : 1;
	dword can_damage_falling_riders : 1;
	dword : 10;
	dword has_handbrake : 1;
	dword : 14;
};

#define VEHICLE_DEFINITION_FLAGS(definition) ((s_vehicle_definition_bits const *)&(definition)->flags)
#define VEHICLE_DRIVING_FLAGS(field) ((s_vehicle_driving_flags const *)&(field))
struct s_vehicle_body_bits
{
	word : 6, is_physics_active : 1, : 1, is_at_rest : 1;
};
#define VEHICLE_BODY_FLAGS(field) ((s_vehicle_body_bits const *)&(field))
struct s_vehicle_vitality_bits
{
	word : 2, body_depleted : 1, : 4, is_invulnerable : 1;
};
#define VEHICLE_VITALITY_FLAGS(field) ((s_vehicle_vitality_bits const *)&(field))
struct s_vehicle_unit_bits
{
	dword : 1, is_controlled : 1, : 21, is_crouching : 1;
};
#define VEHICLE_UNIT_FLAGS(field) ((s_vehicle_unit_bits const *)&(field))
struct s_vehicle_control_bits
{
	dword : 11, is_boost_pressed : 1;
};
struct s_vehicle_unit_definition_bits
{
	dword : 28, can_boost : 1;
};

// Accelerates or decelerates a control for one tick at rates scaled by the magnitude of the input. The sign of the
// input gives the direction, and zero leaves the value alone. A control that moves the other way brakes first.
// If it stops within the tick, it accelerates in the new direction for the rest of the tick.
// Only the speed limit in the requested direction applies.
// @retail 0x2053c0
void vehicle_control_apply_acceleration(real *value, s_vehicle_rates const *rates, real signed_input, real dt)
{
	// Taking both addresses keeps the arguments on the stack.
	(void)&signed_input;
	(void)&dt;
	if (signed_input != 0.0f)
	{
		real acceleration_step = (real)(fabs(signed_input) * rates->acceleration * dt);
		real deceleration_step = (real)(fabs(signed_input) * rates->deceleration * dt);
		if (signed_input > 0.0f)
		{
			if (*value <= -deceleration_step)
				*value += deceleration_step;
			else if (*value >= 0.0f)
				*value += acceleration_step;
			else
				*value = (*value / deceleration_step + 1.0f) * acceleration_step;
			*value = *value > rates->maximum ? rates->maximum : *value;
		}
		else
		{
			if (*value >= deceleration_step)
				*value -= deceleration_step;
			else if (*value <= 0.0f)
				*value -= acceleration_step;
			else
				*value = (*value / deceleration_step - 1.0f) * acceleration_step;
			*value = *value > -rates->negative_limit ? *value : -rates->negative_limit;
		}
	}
}

// Moves a control value toward its target without overshooting and returns whether it arrived.
// input_magnitude must be positive.
// @retail 0x2054b0
bool vehicle_control_approach_target(real *value, s_vehicle_rates const *rates, real input_magnitude, real dt, real target)
{
	bool result = true;
	if (*value > target)
	{
		vehicle_control_apply_acceleration(value, rates, -input_magnitude, dt);
		if (*value <= target)
			*value = target;
		else
			result = false;
	}
	else if (*value < target)
	{
		vehicle_control_apply_acceleration(value, rates, input_magnitude, dt);
		if (*value >= target)
			*value = target;
		else
			result = false;
	}
	return result;
}

// Returns the vehicle's animation state. Its offset must not be NONE.
PRIVATE inline s_animation_state *vehicle_animation_state_get(s_vehicle *vehicle)
{
	return (s_animation_state *)((byte *)vehicle + vehicle->animation_state_offset);
}

// Applies the settings that the level gives a placed vehicle. A vehicle placed closed skips to the end of its
// closing animation or tries idle if the animation fails to start.
// @retail 0xee910
void __stdcall vehicle_place(long vehicle_index, byte const *placement)
{
	unit_apply_placement(vehicle_index, &((s_scenario_unit_placement const *)placement)->unit);
	if (((s_scenario_unit_placement const *)placement)->unit.flags & k_unit_placement_closed)
	{
		if (unit_animation_base_change(vehicle_index, _string_id_default, _string_id_current, _string_id_current, _animation_close, 0.0f, 0, 0))
		{
			vehicle_animation_state_get(VEHICLE_GET(vehicle_index))->channels_finish();
			object_refresh_nodes_and_bounds(vehicle_index);
		}
		else
		{
			unit_animation_base_change(vehicle_index, _string_id_default, _string_id_current, _string_id_current, _animation_idle, 0.0f, 0, 0);
			object_refresh_nodes_and_bounds(vehicle_index);
		}
	}
}

/* Resets the driving controls, engine, suspension and tricks. It clears the ground and animation caches
   and requests a suspension update at rest. A new vehicle starts this way too. */
// @retail 0xee9b0
void __stdcall vehicle_on_physics_detached(long vehicle_index)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	c_animation_in_graph *overlay;
	long i;

	// A reset cancels any shift or trick in progress.
	vehicle->idle_ticks = 0;
	vehicle->driving_flags = 0;
	vehicle->inverted_contact_ticks = 0;
	vehicle->airborne_ticks = 0;
	vehicle->flip_mode = _vehicle_not_flipping;
	vehicle->flip_ticks = 0;
	vehicle->contact_ticks = 0;
	vehicle->trick = _vehicle_no_trick;
	vehicle->brake_ticks = 0;
	vehicle->shift_ticks = 0;
	vehicle->time_in_gear_ticks = 0;
	vehicle->upshift_ticks = 0;
	vehicle->downshift_ticks = 0;
	vehicle->contact_flags = 0;
	vehicle->trick_ticks = (byte)NONE;
	vehicle->speed = 0.0f;
	vehicle->turn = 0.0f;
	vehicle->steering_angle = 0.0f;
	vehicle->boost_cycle_time = 0.0f;
	vehicle->boost_cooldown_time = 0.0f;
	vehicle->wheel_spin = 0.0f;
	vehicle->braked_wheel_spin = 0.0f;
	vehicle->left_wheel_spin = 0.0f;
	vehicle->right_wheel_spin = 0.0f;
	vehicle->turn_rate_fraction = 0.0f;
	vehicle->lift_speed = 0.0f;
	vehicle->engine_angular_velocity = 0.0f;
	vehicle->load_torque = 0.0f;
	vehicle->pending_gear = (char)k_no_pending_gear;
	vehicle->engine_load = 0.0f;
	vehicle->gear = NONE;

	// The suspension needs a fresh sample even if the vehicle starts at rest.
	memset(vehicle->suspension_compression, 0, sizeof(vehicle->suspension_compression));
	memset(vehicle->suspension_samples, 0, sizeof(vehicle->suspension_samples));
	vehicle->script_query_value = 0;
	word *flags = &vehicle->driving_flags;
	*flags |= FLAG(_vehicle_update_suspension_bit);
	object_get_center_of_mass(vehicle_index, &vehicle->support_position);
	vehicle->ground_query_time = NONE;
	vehicle->ground_surface_index = NONE;
	vehicle->ground_object_index = NONE;
	vehicle->ground_sector_index = NONE;
	vehicle->ground_bsp_key = NONE;

	// Clear the cached overlays. vehicle_visit_animation_values looks them up again once
	// the animation graph, weapon class and weapon type are known. Each overlay adds
	// motion to the base pose, for example the spin of a wheel.
	vehicle->animation_graph_index = NONE;
	VEHICLE_OVERLAY(vehicle, _overlay_steering).graph_index = NONE;
	VEHICLE_OVERLAY(vehicle, _overlay_steering).index = NONE;
	VEHICLE_OVERLAY(vehicle, _overlay_lateral_speed).graph_index = NONE;
	VEHICLE_OVERLAY(vehicle, _overlay_lateral_speed).index = NONE;
	VEHICLE_OVERLAY(vehicle, _overlay_requested_speed).graph_index = NONE;
	VEHICLE_OVERLAY(vehicle, _overlay_requested_speed).index = NONE;
	VEHICLE_OVERLAY(vehicle, _overlay_forward_speed).graph_index = NONE;
	VEHICLE_OVERLAY(vehicle, _overlay_forward_speed).index = NONE;
	VEHICLE_OVERLAY(vehicle, _overlay_wheel_spin).graph_index = NONE;
	VEHICLE_OVERLAY(vehicle, _overlay_wheel_spin).index = NONE;
	VEHICLE_OVERLAY(vehicle, _overlay_braked_wheel_spin).graph_index = NONE;
	VEHICLE_OVERLAY(vehicle, _overlay_braked_wheel_spin).index = NONE;
	overlay = &VEHICLE_ACCELERATION_OVERLAY(vehicle, 0);
	for (i = 0; i < (long)NUMBEROF(vehicle->acceleration_overlays); i++)
	{
		overlay->graph_index = NONE;
		overlay->index = NONE;
		overlay++;
	}
}

// Sets up a new vehicle and returns true if it has a physics model. Without one it returns false.
// If the vehicle has an animation state, it starts at the end of its opening animation or tries
// the idle animation if it cannot play the opening animation.
// @retail 0xeeb80
bool __stdcall vehicle_create(long vehicle_index, void const *placement, long out_of_memory_address)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	s_vehicle_tag_definition *definition = VEHICLE_DEFINITION_GET(vehicle);
	bool result = false;

	if (((s_model_tag_view *)g_tag_instances[definition->object.model_tag_index & k_tag_index_mask].bytes)->physics_model_index != NONE)
	{
		vehicle->squad_index = NONE;
		vehicle->next_squad_vehicle_index = NONE;
		vehicle->starting_location_name = _string_id_none;
		vehicle->script_reserved_seats = 0;
		vehicle->actor_reserved_seats = 0;
		vehicle_on_physics_detached(vehicle_index);
		if (definition->physics.flags_low & k_vehicle_disable_physics_step)
			object_set_physics_at_rest(vehicle_index, true);
		if (VEHICLE_GET(vehicle_index)->animation_state_offset != NONE)
		{
			if (unit_animation_base_change(vehicle_index, _string_id_default, _string_id_current, _string_id_current, _animation_open, 0.0f, 0, 0))
			{
				vehicle_animation_state_get(vehicle)->channels_finish();
				return true;
			}
			unit_animation_base_change(vehicle_index, _string_id_default, _string_id_current, _string_id_current, _animation_idle, 0.0f, 0, 0);
		}
		result = true;
	}
	return result;
}

PRIVATE inline void vehicle_approach(real *value, s_vehicle_rates const *rates, real target, real dt);

/* Steers toward the driver's heading and updates forward and sideways speed commands.
   heading_error is the angle in radians after applying the tag's exponent, positive left and capped at half a turn.
   The wheels turn at a limited rate, reversed in reverse gear. Braking slows both commands unless boosting or doing a trick. */
// @retail 0xeec90
void vehicle_steer_toward_heading(long vehicle_index, real *heading_error)
{
	real dt = g_game_time_globals->seconds_per_tick;
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	s_vehicle_tag_definition *definition = VEHICLE_DEFINITION_GET(vehicle);
	vector3f const *forward = &vehicle->forward;
	vector3f left;

	cross3f(&vehicle->up, forward, &left);
	real angle = (real)atan2(left.k * vehicle->facing_goal.k + left.j * vehicle->facing_goal.j +
		left.i * vehicle->facing_goal.i, dot3f(&vehicle->facing_goal, forward));

	// Brake both axes or approach the requested forward and sideways speeds.
	if (TEST_FIELD_BIT(VEHICLE_DRIVING_FLAGS(vehicle->driving_flags)->is_braking) &&
		!vehicle_is_performing_trick(vehicle_index) && !(unit_get_boost_fraction(vehicle_index) > 0.0f))
	{
		vehicle_control_approach_target(&vehicle->speed, &definition->speed, 1.0f, dt, 0.0f);
		vehicle_control_approach_target(&vehicle->turn, &definition->slide, 1.0f, dt, 0.0f);
	}
	else
	{
		real throttle = vehicle->throttle;
		s_vehicle_rates const *rates = &definition->speed;
		real requested_speed = (0.0f > throttle ? rates->negative_limit : rates->maximum) * throttle;
		vehicle_approach(&vehicle->speed, rates, requested_speed, dt);
		real turn_input = vehicle->steering;
		rates = &definition->slide;
		requested_speed = (0.0f > turn_input ? rates->negative_limit : rates->maximum) * turn_input;
		vehicle_approach(&vehicle->turn, rates, requested_speed, dt);
	}

	// Curve the heading error before applying the wheel limits.
	real maximum_angle = (definition->maximum_steering_angle == 0.0f ? 1.0 : definition->maximum_steering_angle) *
		k_heading_radians_per_degree;
	real exponent = definition->steering_exponent == 0.0f ? 1.0 : definition->steering_exponent;

	if (angle < -k_unit_half_turn)
		angle = -k_unit_half_turn;
	else if (angle > k_unit_half_turn)
		angle = k_unit_half_turn;

	real ratio = (real)fabs(angle / maximum_angle);
	real sign = angle >= 0.0f ? 1.0f : -1.0f;
	real eased = (real)pow(ratio, exponent) * sign * maximum_angle;

	if (eased < -k_unit_half_turn)
		eased = -k_unit_half_turn;
	else if (eased > k_unit_half_turn)
		eased = k_unit_half_turn;

	// Reverse the wheel response in reverse gear and stop at the target angle.
	real target = vehicle->gear == _reverse_gear ? 0.0f - eased : eased;
	real rate = definition->maximum_turn_rate * k_radians_per_degree;
	// The tag stores the upper limit first.
	real_bounds angles = definition->steering_angles;
	real minimum = angles.hi * k_radians_per_degree;
	real maximum = angles.lo * k_radians_per_degree;
	real difference = target - vehicle->steering_angle;

	if (difference != 0.0f)
	{
		real direction = difference > 0.0f ? 1.0f : -1.0f;

		vehicle->steering_angle = direction * rate * dt + vehicle->steering_angle;
		if (minimum > vehicle->steering_angle)
			vehicle->steering_angle = minimum;
		else if (vehicle->steering_angle > maximum)
			vehicle->steering_angle = maximum;

		real remaining = target - vehicle->steering_angle;

		if (remaining != 0.0f)
			remaining = remaining > 0.0f ? 1.0f : -1.0f;
		if (direction != remaining)
			vehicle->steering_angle = target;
	}
	*heading_error = eased;
}

// Fallback heading when the horizontal direction is shorter than 0.0001.
extern vector2f *g_real_math_unit_i2d;

// Sets the horizontal and vertical components of a 2D vector.
PRIVATE inline void vector2f_assign(vector2f *vector, real horizontal, real vertical)
{
	vector->i = horizontal;
	vector->j = vertical;
}

// Turns a direction a quarter turn to the left. The result must be a separate vector.
PRIVATE inline void vector2f_perpendicular(vector2f const *vector, vector2f *result)
{
	result->i = 0.0f - vector->j;
	result->j = vector->i;
}

// Adds a scaled direction to the base vector and writes the sum to result.
PRIVATE inline void vector2f_add_scaled(vector2f const *base, vector2f const *direction, real scale, vector2f *result)
{
	result->i = direction->i * scale + base->i;
	result->j = direction->j * scale + base->j;
}

/* Selects gear and turn from the stick relative to the driver's heading. At least 110 degrees
   from the blended driver and vehicle headings selects reverse (gear 0). Changing gear needs
   nonzero input, and the reversing flag needs magnitude above 0.3. Both tests count lift.
   Full turn takes a scaled angle of 45 degrees either way. */
// @retail 0xef070
void vehicle_update_direct_steering(long vehicle_index)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	s_vehicle_tag_definition *definition = VEHICLE_DEFINITION_GET(vehicle);
	vector2f stick_forward;
	vector2f forward;
	vector2f heading;
	vector2f input;

	real input_magnitude_squared = length_sq3f(&vehicle->movement_input);

	// The driver's heading puts the stick direction in world space.
	stick_forward.xy = vehicle->facing_goal.xy;
	planar_normalize(&stick_forward);
	vector2f_assign(&input,
		vehicle->throttle * stick_forward.i - vehicle->steering * stick_forward.j,
		vehicle->throttle * stick_forward.j + vehicle->steering * stick_forward.i);
	forward.xy = vehicle->forward.xy;
	if (planar_normalize(&forward) == 0.0f)
		forward = *g_real_math_unit_i2d;

	vector2f left;
	vector2f_perpendicular(&forward, &left);

	heading.xy = vehicle->facing_goal.xy;
	if (planar_normalize(&heading) == 0.0f)
		heading = *g_real_math_unit_i2d;

	// The vehicle's heading gains weight as the two headings diverge.
	real forward_weight = 1.0f - dot_product2d(&heading, &forward);
	vector2f blend;
	vector2f_add_scaled(&heading, &forward, forward_weight, &blend);
	if (planar_normalize(&blend) == 0.0f)
		blend = forward;

	vector2f blend_left;
	vector2f_perpendicular(&blend, &blend_left);

	bool reversing = (real)fabs(atan2(dot_product2d(&input, &blend_left), dot_product2d(&blend, &input))) >= k_reverse_input_angle;
	real angle = (real)atan2(dot_product2d(&input, &left), dot_product2d(&forward, &input));
	real offset;

	// Reverse measures the turn from the rear of the vehicle.
	if (reversing)
		offset = angle > 0.0f ? -k_unit_half_turn : k_unit_half_turn;
	else
		offset = 0.0f;
	angle = offset + angle;
	vehicle->gear = length_sq3f(&vehicle->movement_input) != 0.0f ? !reversing : vehicle->gear;

	// The slide rates limit how quickly the turn changes.
	real steer = PIN(definition->steering_scale * angle, -k_unit_eighth_turn, k_unit_eighth_turn) * k_inverse_vehicle_eighth_turn;
	s_vehicle_rates const *rates = &definition->slide;
	real requested_turn = (0.0f > steer ? rates->negative_limit : rates->maximum) * steer;
	real dt = g_game_time_globals->seconds_per_tick;

	vehicle_approach(&vehicle->turn, rates, requested_turn, dt);
	word_flags_set(&vehicle->driving_flags, _vehicle_reversing_bit, reversing && input_magnitude_squared > k_reversing_flag_input_squared);
}

// Flight tuning. Trick durations and cooldown are in seconds.
real g_vehicle_flight_trick_cooldown = 1.5f;
real g_vehicle_loop_trick_duration = 1.5f;
real g_vehicle_roll_trick_duration = 1.5f;
real g_vehicle_flight_lift_max_speed = 1.5f;
real g_vehicle_flight_lift_min_speed = 0.5f;
real g_vehicle_roll_lateral_speed_scale = 7.5f;
real g_vehicle_flight_idle_deceleration_scale = 0.1f;
real g_vehicle_flight_minimum_throttle = 0.4f;
real g_vehicle_flight_pitch_speed_scale = 0.4f;

// The left axis of the negative identity points right. The global uses a non-const pointer to this axis.
vector3f *g_real_math_right3d = (vector3f *)&g_matrix4x3_negative_identity.left;

/* Moves a value toward a target by the definition's rates, without passing it. */
PRIVATE inline void vehicle_approach(real *value, s_vehicle_rates const *rates, real target, real dt)
{
	if (*value > target)
	{
		vehicle_control_apply_acceleration(value, rates, -1.0f, dt);
		if (target >= *value)
			*value = target;
	}
	else if (target > *value)
	{
		vehicle_control_apply_acceleration(value, rates, 1.0f, dt);
		if (*value >= target)
			*value = target;
	}
}

/* Turns the driver's input into this tick's braking, handbrake, boost and steering. Flight raises nonnegative
   throttle to the minimum if needed. On vehicles with a handbrake the boost button also holds it. On vehicles
   that can boost, a boost request or trick sets full forward input except during rolls, which set full sideways
   input. heading_error gets the eased angle in radians for heading steering and zero for direct steering. */
// @retail 0xef4f0
void __stdcall vehicle_update_controls(long vehicle_index, real *heading_error)
{
	s_vehicle_header *header = VEHICLE_HEADER_GET(vehicle_index);
	s_vehicle *vehicle = header->vehicle;
	s_vehicle_tag_definition *definition = VEHICLE_DEFINITION_GET(vehicle);
	bool performing_trick = vehicle_is_performing_trick(vehicle_index);
	bool boost_requested = performing_trick || (vehicle->input_buttons & k_unit_boost_button);

	if (definition->type == _vehicle_flight)
	{
		real throttle = PIN(vehicle->throttle, 0.0f, g_vehicle_flight_minimum_throttle);

		if (throttle == vehicle->throttle)
			vehicle->throttle = g_vehicle_flight_minimum_throttle;
	}
	*heading_error = 0.0f;

	// If the tag enables it, throttle against the commanded speed brakes even with the button up.
	word_flags_set(&vehicle->driving_flags, _vehicle_braking_bit, (vehicle->input_buttons & k_vehicle_brake_button) ||
		TEST_FIELD_BIT(VEHICLE_DEFINITION_FLAGS(definition)->brakes_on_reverse) &&
		(vehicle->throttle > 0.0f && 0.0f > vehicle->speed || 0.0f > vehicle->throttle && vehicle->speed > 0.0f));
	if (TEST_FIELD_BIT(VEHICLE_DEFINITION_FLAGS(definition)->has_handbrake))
		word_flags_set(&vehicle->driving_flags, _vehicle_handbrake_bit,
			TEST_FIELD_BIT(((s_vehicle_control_bits const *)&vehicle->input_buttons)->is_boost_pressed));

	// The boost flag follows the timer and stays set until only the cooldown remains.
	// A boost request or trick overrides stick input on vehicles that can boost.
	vehicle->driving_flags &= ~FLAG(_vehicle_boosting_bit);
	if (TEST_FIELD_BIT(((s_vehicle_unit_definition_bits const *)&definition->unit.flags)->can_boost) &&
		(boost_requested || vehicle->boost_cycle_time > 0.0f))
	{
		word_flags_set(&vehicle->driving_flags, _vehicle_boosting_bit, vehicle->boost_cycle_time > vehicle->boost_cooldown_time);
		if (boost_requested)
		{
			vector3f *input = &vehicle->movement_input;

			*input = *g_real_math_forward3d;
			if (performing_trick)
			{
				if (vehicle->trick == _vehicle_roll_left)
				{
					real rate;

					*input = *g_real_math_left3d;
					if (definition->slide.maximum >= 0.0f)
						rate = definition->slide.maximum;
					else
						rate = 0.0f - definition->slide.maximum;
					vehicle->turn = rate;
				}
				else if (vehicle->trick == _vehicle_roll_right)
				{
					real rate;

					*input = *g_real_math_right3d;
					if (definition->slide.negative_limit >= 0.0f)
						rate = definition->slide.negative_limit;
					else
						rate = 0.0f - definition->slide.negative_limit;
					vehicle->turn = 0.0f - rate;
				}
			}
		}
	}

	switch (definition->steering_mode)
	{
	case _steer_toward_heading:
		vehicle_steer_toward_heading(vehicle_index, heading_error);
		break;
	case _steer_direct:
		vehicle_update_direct_steering(vehicle_index);
		break;
	}

	// The engine input can track the root node (the first model transform) instead of the body.
	// No code found sets this flag or root_throttle.
	if (TEST_FIELD_BIT(VEHICLE_DRIVING_FLAGS(vehicle->driving_flags)->tracks_root_motion))
	{
		s_vehicle *current = VEHICLE_GET(vehicle_index);
		point3f const *root = &((transform4x3f const *)((byte *)current + current->node_matrices_offset))->position;
		real dt = g_game_time_globals->seconds_per_tick;
		real root_input = vehicle->root_throttle;
		s_vehicle_rates const *rates = &definition->speed;
		real requested_speed = (0.0f > root_input ? rates->negative_limit : rates->maximum) *
			root_input;

		vehicle_approach(&vehicle->root_speed, rates, requested_speed, dt);
		vector3d_from_points3d(&vehicle->previous_root_position, root, &vehicle->root_displacement);
		vehicle->previous_root_position = *root;
	}
}

/* Returns the vehicle's flip mode. A function to match the original's code. */
PRIVATE inline byte vehicle_flip_mode(s_vehicle const *vehicle)
{
	return vehicle->flip_mode;
}

/* Advances the flip requested by unit_action_vehicle_flip one tick and returns true if it requests a spin.
   The flip mode selects the axis and direction. The flip ends after two seconds or when nearly upright.
   Differential drive keeps only the component of linear velocity along the forward axis. */
// @retail 0xef870
bool vehicle_update_flip_recovery(long vehicle_index)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	s_vehicle_tag_definition *definition = VEHICLE_DEFINITION_GET(vehicle);
	bool result = false;

	if (!(TEST_FIELD_BIT(VEHICLE_DRIVING_FLAGS(vehicle->driving_flags)->is_flipping) && vehicle->flip_mode &&
		(long)vehicle->flip_ticks < real_to_long((real)g_game_time_globals->ticks_per_second * k_flip_timeout_seconds) &&
		k_flip_upright_threshold >= vehicle->up.k))
	{
		vehicle->flip_ticks = 0;
		vehicle->flip_mode = _vehicle_not_flipping;
		word_flags_set(&vehicle->driving_flags, _vehicle_flipping_bit, false);
	}
	else
	{
		real strength = vehicle->flip_mode == _flip_forward_positive || vehicle->flip_mode == _flip_side_positive
			? k_flip_strength : -k_flip_strength;
		vector3f linear_velocity;
		vector3f angular_velocity;
		vector3f axis;
		vector3f const *up = &vehicle->up;

		// Start with the side or forward axis selected by the flip mode.
		object_root_read_velocities(vehicle_index, &linear_velocity, &angular_velocity);
		if (vehicle_flip_mode(vehicle) == _flip_side_positive || vehicle->flip_mode == _flip_side_negative)
		{
			cross3f_staged(&vehicle->forward, up, &axis);
		}
		else
		{
			axis = vehicle->forward;
		}

		// Clamp the tilt-based rate before applying signed flip strength.
		real rate = up->k / g_game_time_globals->seconds_per_tick * -k_flip_rate_scale;

		if (definition->flip_rate.lo > rate)
			rate = definition->flip_rate.lo;
		else if (rate > definition->flip_rate.hi)
			rate = definition->flip_rate.hi;
		strength *= rate;
		// A raised or lowered nose tilts the forward flip axis.
		if (vehicle->flip_mode == _flip_forward_positive || vehicle->flip_mode == _flip_forward_negative)
		{
			vector3f side;

			cross3f_staged(&vehicle->forward, &vehicle->up, &side);
			vector3f_add_scaled(&axis, &side, 0.0f - vehicle->forward.k, &axis);
		}
		vector3f_scale(&axis, strength, &angular_velocity);
		if (definition->type == _vehicle_differential_drive)
		{
			vector3f_scale(&vehicle->forward, dot3f(&vehicle->forward, &linear_velocity), &linear_velocity);
		}
		object_change_velocities_and_wake(vehicle_index, &linear_velocity, &angular_velocity);
		vehicle->flip_ticks++;
		result = true;
	}
	return result;
}

/* Returns whether a control that the definition names keeps the vehicle's physics awake. */
// @retail 0xefb60
bool vehicle_has_active_controls(long vehicle_index)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	s_vehicle_tag_definition *definition = VEHICLE_DEFINITION_GET(vehicle);

	return TEST_FIELD_BIT(VEHICLE_DEFINITION_FLAGS(definition)->drive_prevents_sleep) && (vehicle->speed != 0.0f || vehicle->gear != NONE) ||
		TEST_FIELD_BIT(VEHICLE_DEFINITION_FLAGS(definition)->steering_prevents_sleep) && vehicle->steering_angle != 0.0f ||
		TEST_FIELD_BIT(VEHICLE_DEFINITION_FLAGS(definition)->driver_prevents_sleep) && vehicle->driver_power != 0.0f ||
		TEST_FIELD_BIT(VEHICLE_DEFINITION_FLAGS(definition)->gunner_prevents_sleep) && vehicle->gunner_power != 0.0f ||
		TEST_FIELD_BIT(VEHICLE_DEFINITION_FLAGS(definition)->slide_prevents_sleep) && vehicle->turn != 0.0f;
}

/* Scales a control value down, or sets it to zero when it is small. */
PRIVATE inline void vehicle_decay(real *value, real scale)
{
	real magnitude = *value >= 0.0f ? *value : 0.0f - *value;

	if (k_vehicle_control_cutoff > magnitude)
		*value = 0.0f;
	else
		*value = *value * scale;
}

// Lets the controls of a disabled vehicle decay toward zero, so that it coasts.
// Puts it into neutral and releases the handbrake.
// @retail 0xefc30
void vehicle_decay_controls(long vehicle_index)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	real scale = g_game_time_globals->seconds_per_tick * k_vehicle_control_decay_rate;

	/* The second lookup and the flag's bit field match the original's code. */
	VEHICLE_GET(vehicle_index)->gear = NONE;
	((s_vehicle_driving_flags *)&vehicle->driving_flags)->is_handbrake_engaged = false;
	vehicle_decay(&vehicle->engine_angular_velocity, scale);
	vehicle_decay(&vehicle->speed, scale);
	vehicle_decay(&vehicle->steering_angle, scale);
	vehicle_decay(&vehicle->turn, scale);
	vehicle_decay(&vehicle->lift_speed, scale);
	vehicle_decay(&vehicle->turn_rate_fraction, scale);
}

/* Points a contact's normal up and gives it the default material and no compression. */
PRIVATE __forceinline void reset_vehicle_contact(s_friction_point *contact)
{
	contact->normal = *g_real_math_up3d;
	contact->material_index = g_physlib_default_material_index;
	real *compression = &contact->compression;
	*compression = 0.0f;
}

// Updates a contact's normal, material and compression from the collision query.
// A miss resets all three and leaves the surface velocity and contact handle unchanged.
// A hit clears the handle and copies the surface velocity. The slip calculation uses
// that velocity only when has_surface_velocity is set.
// @retail 0x207ab0
void vehicle_apply_contact_result(
	s_vehicle_physics_state *state, long contact_index, s_query_batch_result const *result)
{
	s_friction_point *contact = &state->contacts[contact_index];
	s_friction_point_definition *definition = &state->definition->friction_points[contact_index];
	reset_vehicle_contact(contact);
	if (result->found)
	{
		contact->material_index = result->material.m_index;
		contact->normal = result->normal;
		contact->compression = PIN(definition->radius - result->distance,
			k_vehicle_minimum_contact_compression, definition->radius);
		contact->contact_handle = NONE;
		contact->has_surface_velocity = result->has_surface_velocity;
		contact->ground_velocity = result->surface_vector;
	}
}

// This view of s_damage_event in damage_event.h has a plain material index, which a new event
// leaves alone, to match the original's code.
#define s_vehicle_damage_event_view s_damage_event
struct s_vehicle_damage_event_view
{
	long definition_index;
	byte fields_before_material[0x7c - 0x4];
	short material_index;
	byte fields_after_material[0x88 - 0x7e];
};
#undef s_vehicle_damage_event_view

CHECK_SIZE(s_damage_event, 0x88);
CHECK_OFFSET(s_damage_event, material_index, 0x7c);

bool __stdcall vehicle_update_suspension(long vehicle_index, bool stagger_and_smooth);
s_vehicle_physics_state *vehicle_clear_contact_materials(s_vehicle_physics_state *state);
void __stdcall vehicle_update_differential_drive(long vehicle_index, s_vehicle_physics_state *state);
void __stdcall vehicle_update_wheel_drive(long vehicle_index, s_vehicle_physics_state *state);
void __stdcall vehicle_apply_hover_thrust(long vehicle_index, s_vehicle_physics_state *state);
void __stdcall vehicle_update_skating_physics(long vehicle_index, s_vehicle_physics_state *state, real heading_error);
void __stdcall vehicle_update_flight_physics(long vehicle_index, s_vehicle_physics_state *state);
void vehicle_update_ground_effects(long vehicle_index);
void __stdcall vehicle_update_contact_timers(long vehicle_index, s_vehicle_physics_state *state);

/* Updates driving, suspension and animation for one tick and returns whether the vehicle needs to stay awake.
   A fast fall can damage riders. An attached vehicle, the no-drive type and one disabled by damage skip the drive.
   At rest with idle controls, the suspension can settle once more before the vehicle skips
   further physics steps. */
// @retail 0xefde0
bool __stdcall vehicle_on_simulation_tick(long vehicle_index)
{
	s_vehicle_physics_state state;
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	s_vehicle_tag_definition const *definition = VEHICLE_DEFINITION_GET(vehicle);
	bool disabled_by_damage = vehicle_is_disabled_by_damage(vehicle_index);
	bool keep_awake = false;
	word body_flags = vehicle->rigid_body_flags;
	vector3f linear_velocity;

	// Phantom shapes exert forces on bodies that overlap them. Apply those forces even on vehicles
	// that skip driving.
	if (field_bit_test(body_flags, _vehicle_has_phantom_bit) && vehicle->physlib_component_index != NONE)
	{
		s_physlib_component *component = physlib_component_get(vehicle->physlib_component_index);
		real powered = (vehicle->input_buttons & k_vehicle_phantom_power_button) ? 1.0f : 0.0f;
		real open = field_bit_test(body_flags, _vehicle_phantom_open_bit) ? 1.0f : 0.0f;
		real force_scale = MAX(powered, open);

		physlib_component_apply_phantom_forces(component, force_scale);
		physlib_component_refresh_phantom_bodies(component);
		if (force_scale > 0.0f)
			keep_awake = true;
	}
	if (!field_bit_test(vehicle->rigid_body_flags, _vehicle_body_at_rest_bit))
	{
		vehicle->last_active_time = game_time_clock_tick_count();
		keep_awake = true;
	}
	if (disabled_by_damage)
		vehicle_decay_controls(vehicle_index);

	// An attached vehicle follows its parent. Only a free body drives itself.
	s_vehicle_physics_definition const *physics = &definition->physics;
	if (definition->type != _vehicle_no_drive && !disabled_by_damage && field_bit_test(vehicle->rigid_body_flags, _unit_physics_active_bit))
	{
		if (vehicle->parent_index != NONE)
		{
			object_set_physics_at_rest(vehicle_index, true);
		}
		else if (!(physics->flags & k_vehicle_disable_physics_step))
		{
			real heading_error = 0.0f;

			vehicle_update_controls(vehicle_index, &heading_error);
			keep_awake |= vehicle_update_flip_recovery(vehicle_index);

			// At rest with no active controls, skip the drive and settle pending suspension without smoothing.
			if (field_bit_test(vehicle->rigid_body_flags, _vehicle_body_at_rest_bit) && !vehicle_has_active_controls(vehicle_index))
			{
				// The high byte of the flags is tested alone to match the original's code.
				if ((((byte const *)&vehicle->driving_flags)[1] & k_update_suspension_high_byte_mask) && vehicle->physlib_component_index != NONE)
				{
					s_physlib_component *component = physlib_component_get(vehicle->physlib_component_index);
					s_vehicle_query_bounds bounds;

					if (vehicle_get_contact_query_bounds(component, physics, &bounds))
					{
						transform4x3f matrix;

						object_compute_world_transform(vehicle_index, &matrix);
						physlib_component_update_query_bounds(component, &matrix, &bounds);
						vehicle_update_suspension(vehicle_index, false);
						object_cancel_pose_blend(vehicle_index);
					}
				}
			}
			else
			{
				// Clear all 16 material indices. Preparation zeros only the contacts in use.
				vehicle_clear_contact_materials(&state);
				keep_awake = true;
				object_root_read_velocities(vehicle_index, &linear_velocity, NULL);
				if (vehicle_prepare_physics_state(&state, vehicle_index))
				{
					if (!field_bit_test(vehicle->driving_flags, _vehicle_fixed_motion_bit))
					{
						switch (definition->type)
						{
						case _vehicle_differential_drive:
							vehicle_update_differential_drive(vehicle_index, &state);
							break;
						case _vehicle_wheel_drive:
							vehicle_update_wheel_drive(vehicle_index, &state);
							break;
						case _vehicle_kind_hover:
							vehicle_apply_hover_thrust(vehicle_index, &state);
							break;
						case _vehicle_skating:
							vehicle_update_skating_physics(vehicle_index, &state, heading_error);
							break;
						case _vehicle_flight:
							vehicle_update_flight_physics(vehicle_index, &state);
							break;

						// The outer drive test excludes this case.
						case _vehicle_no_drive:
							vehicle_apply_physics_step(vehicle_index, &state, 0.0f, NULL, NULL);
							break;
						}
					}

					// Update effects, suspension and time on the ground even with fixed motion.
					vehicle_update_ground_effects(vehicle_index);
					vehicle_update_suspension(vehicle_index, true);
					vehicle_update_contact_timers(vehicle_index, &state);

					// The model reads the mean compression across all hover points.
					long count = physics->hover_point_count;
					real total = 0.0f;
					__assume(count <= k_vehicle_hover_point_capacity);
					for (long i = 0; i < count; i++)
					{
						total += state.points[i].compression;
					}
					vehicle->average_hover_compression = count ? total / (real)count : 0.0f;

					if (TEST_FIELD_BIT(VEHICLE_BODY_FLAGS(vehicle->rigid_body_flags)->is_physics_active) &&
						((1 << definition->type) & k_vehicle_flight_bounds_mask) &&
						vehicle->driver_power > 0.0f && !unit_is_controlled_by_actor(vehicle_index) &&
							!TEST_FIELD_BIT(VEHICLE_VITALITY_FLAGS(vehicle->vitality_flags)->body_depleted))
					{
						// Pull a hover or flight vehicle that has driver power and no actor at the controls back
						// within the level's flight limits. Zero disables a limit.
						s_structure_bsp_tag const *bsp = g_loaded_level_section;
						real lower = bsp->flight_height_lower;
						real upper = bsp->flight_height_upper;
						real radius = bsp->flight_radius;
						real rate = g_game_time_globals->seconds_per_tick * k_flight_boundary_return_rate;
						real damping = (real)pow(k_flight_boundary_damping, (double)g_game_time_globals->seconds_per_tick);
						point3f const *position = &vehicle->position;

						object_root_read_velocities(vehicle_index, &linear_velocity, NULL);
						if (lower != 0.0f && lower > position->z)
							linear_velocity.k = (lower - position->z) * rate + linear_velocity.k * damping;
						if (upper != 0.0f && position->z > upper)
							linear_velocity.k = (upper - position->z) * rate + linear_velocity.k * damping;
						if (radius != 0.0f)
						{
							vector3f offset;
							real distance_squared;

							vector3d_from_points3d(position, &bsp->flight_center, &offset);

							distance_squared = length_sq3f(&offset);

							if (distance_squared > radius * radius)
							{
								real distance = (real)sqrt(distance_squared);

								vector3f_scale(&offset, (distance - radius) / distance * rate, &offset);
								linear_velocity.k *= damping;
								vector3f_add(&linear_velocity, &offset, &linear_velocity);
							}
						}
						object_change_velocities_and_wake(vehicle_index, &linear_velocity, NULL);
					}
				}
			}

			/* A fast fall can damage all vulnerable bipeds attached directly to the vehicle. */
			if (g_current_game->simulation_mode != _simulation_distributed_client &&
				TEST_FIELD_BIT(((s_vehicle_definition_bits const *)&definition->flags)->can_damage_falling_riders))
			{
				s_falling_damage_settings const *fall = (s_falling_damage_settings const *)g_globals_tag->falling_damage;

				object_root_read_velocities(vehicle_index, &linear_velocity, NULL);
				if (0.0f - fall->fatal_fall_speed > linear_velocity.k)
				{
					long child_index = vehicle->first_child_index;

					while (child_index != NONE)
					{
						s_object_common_datum *child = OBJECT_DATUM_AT(child_index);

						if (((1 << child->object_type) & k_object_biped_flag) &&
							!TEST_FIELD_BIT(VEHICLE_VITALITY_FLAGS(child->vitality_flags)->is_invulnerable))
						{
							s_damage_event damage;

							damage.material_index = NONE;
							damage_event_initialize(&damage, fall->fatal_fall_damage_index);
							damage_apply_to_object(&damage, child_index, NONE, NONE, NONE, NULL);
						}
						child_index = child->next_sibling_index;
					}
				}
			}

			/* Move the crouch fraction toward the requested position. */
			SET_FLAG(vehicle->state_flags, _unit_crouching_bit, vehicle->input_buttons & k_vehicle_crouch_button);
			if (TEST_FIELD_BIT(VEHICLE_UNIT_FLAGS(vehicle->state_flags)->is_crouching))
			{
				if (1.0f > vehicle->crouch)
				{
					vehicle->crouch += definition->crouch_transition_rate * g_game_time_globals->seconds_per_tick;
					vehicle->crouch = MIN(vehicle->crouch, 1.0f);
					keep_awake = true;
				}
			}
			else if (vehicle->crouch > 0.0f)
			{
				vehicle->crouch -= definition->crouch_transition_rate * g_game_time_globals->seconds_per_tick;
				vehicle->crouch = MAX(vehicle->crouch, 0.0f);
				keep_awake = true;
			}

			// From the tag's switch speed on, the model shows its fast regions. The handbrake keeps the regions of
			// the wheels that use it out of the mask.
			bool fast = fabs(vehicle->speed) >= definition->region_switch_speed;
			bool handbrake_engaged = TEST_FIELD_BIT(VEHICLE_DRIVING_FLAGS(vehicle->driving_flags)->is_handbrake_engaged);
			bool regions_change = handbrake_engaged ? fast != TEST_FIELD_BIT(VEHICLE_DRIVING_FLAGS(vehicle->driving_flags)->has_masked_fast_regions) :
				fast != TEST_FIELD_BIT(VEHICLE_DRIVING_FLAGS(vehicle->driving_flags)->has_fast_regions);

			if (regions_change)
			{
				dword mask = fast ? k_all_vehicle_regions : 0;

				if (handbrake_engaged)
				{
					long i = 0;

					while (i < definition->physics.contact_count)
					{
						s_friction_point_definition *wheel = &definition->physics.friction_points[i];

						if (TEST_FIELD_BIT(wheel->flags.uses_handbrake) && wheel->region_index != NONE)
							mask &= ~(1 << wheel->region_index);
						i++;
					}
				}
				object_set_region_state_flag(vehicle_index, NONE, _region_fast_bit, mask);
				if (TEST_FIELD_BIT(VEHICLE_DRIVING_FLAGS(vehicle->driving_flags)->is_handbrake_engaged))
				{
					word_flags_set(&vehicle->driving_flags, _vehicle_masked_fast_regions_bit, fast);
					word_flags_set(&vehicle->driving_flags, _vehicle_fast_regions_bit, false);
				}
				else
				{
					word_flags_set(&vehicle->driving_flags, _vehicle_masked_fast_regions_bit, false);
					word_flags_set(&vehicle->driving_flags, _vehicle_fast_regions_bit, fast);
				}
			}
		}
	}

	// A vehicle without a parent needs the late pose update unless its physics component is at rest.
	// An unfinished, unfrozen base animation also needs it if the requested set is non-idle, even for an idle clip.
	bool free_body_needs_update = false;

	if (vehicle->parent_index == NONE &&
		(vehicle->physlib_component_index == NONE || !TEST_FIELD_BIT(VEHICLE_BODY_FLAGS(vehicle->rigid_body_flags)->is_at_rest)))
	{
		free_body_needs_update = true;
	}
	if ((unit_animation_base_is_unfinished(vehicle_index) && unit_animation_get_name(vehicle_index) != _animation_idle) ||
		free_body_needs_update)
	{
		keep_awake = true;
		object_request_late_update(vehicle_index);
	}

	// Advance the action and animation channels, then clear the ground hit but keep the cached sector.
	// Request the current mode and set with allow_idle and crouched both false. The update can still choose others.
	long animation_request[k_animation_request_words];

	memset(animation_request, 0, sizeof(animation_request));
	animation_request[0] = _string_id_current;
	animation_request[1] = _string_id_current;

	bool result = unit_action_advance_active_requests(vehicle_index);

	result |= unit_animation_advance_channels(vehicle_index, animation_request);
	vehicle->ground_surface_index = NONE;
	vehicle->unused_ground_index = NONE;
	vehicle->ground_object_index = NONE;
	vehicle->ground_bsp_key = NONE;
	object_get_center_of_mass(vehicle_index, &vehicle->support_position);
	result |= keep_awake;
	return result;
}

/* Sets the ground material of all sixteen contacts to none and returns state.
   The caller ignores the return value, which matches the original's code. */
// @retail 0xf06c0
s_vehicle_physics_state *vehicle_clear_contact_materials(s_vehicle_physics_state *state)
{
	s_friction_point *contact = state->contacts;
	short i;

	for (i = k_vehicle_contact_capacity; i; i--)
	{
		contact->material_index = NONE;
		contact++;
	}
	return state;
}

/* The node transforms that the vehicle's animations are sampled into */
struct s_vehicle_animation_sample
{
	long node_count;
	real_quaternion_transform *transforms;
	dword const *node_mask;
};

struct s_render_model_tag_view;

/* Receives a started animation and the ratio that selects its pose. user comes unchanged from the caller of
   vehicle_visit_animation_values. */
typedef void (__stdcall *vehicle_animation_value_callback)(long vehicle_index, s_render_model_tag_view *render_model,
	c_animation_channel *channel, real ratio, real pitch, real weight, void *user);

/* Samples a vehicle animation at the pose selected by ratio. An aiming screen is a grid of poses
   selected by yaw and pitch in radians. For a screen, ratio supplies the yaw. For other animations,
   0 selects the first frame and 1 the last. The channel must resolve to an animation. */
// @retail 0xf06e0
void __stdcall vehicle_sample_animation_value(long vehicle_index, s_render_model_tag_view *render_model,
	c_animation_channel *channel, real ratio, real pitch, real weight, void *user)
{
	s_vehicle_animation_sample *sample = (s_vehicle_animation_sample *)user;
	s_animation *animation = NULL;

	if (channel->animation_id.index != NONE)
	{
		animation = animation_graph_resolve_and_request(graph_tag_get(channel->graph_tag_index), channel->animation_id);
	}
	if (animation->blend_screen != NONE)
	{
		channel->sample_aiming(ratio, pitch, weight, sample->node_mask, sample->node_count, sample->transforms);
	}
	else
	{
		channel->sample_ratio(ratio, weight, sample->node_count, sample->transforms, sample->node_mask);
	}
}

/* Maps full reverse to 0 and full forward to 1. Rest or a nonpositive speed limit gives 0.5. */
PRIVATE __forceinline real vehicle_speed_fraction(real speed, s_vehicle_tag_definition const *definition)
{
	real reverse_limit = definition->speed.negative_limit;
	real forward_limit = definition->speed.maximum;
	real result = 0.5f;

	if (speed > 0.0f)
	{
		if (forward_limit > 0.0f)
		{
			result = speed / forward_limit * 0.5f;
			result += 0.5f;
		}
	}
	else if (reverse_limit > 0.0f)
	{
		result = speed / reverse_limit * 0.5f;
		result += 0.5f;
	}
	return PIN(result, 0.0f, 1.0f);
}

/* Calls the callback with each started animation's value, in order of steering, speed,
   wheel spin, suspension compression and ride acceleration. Requires a render model and
   animation state. Suspension entries come straight from the graph. The vehicle stores the others and
   looks them up again when its graph changes, once its weapon class and type are known. */
// @retail 0xf0760
void __stdcall vehicle_visit_animation_values(long vehicle_index, vehicle_animation_value_callback callback, void *user)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	s_vehicle_tag_definition *definition = VEHICLE_DEFINITION_GET(vehicle);
	// This lookup uses the render model index. The suspension lookup below uses the active graph.
	s_render_model_tag_view *render_model = (s_render_model_tag_view *)g_tag_instances[
		((s_model_tag_view const *)g_tag_instances[definition->object.model_tag_index & k_tag_index_mask].bytes)->
			render_model_index & k_tag_index_mask].bytes;
	vector3f linear_velocity;

	object_root_read_velocities(vehicle_index, &linear_velocity, NULL);
	if (render_model && VEHICLE_GET(vehicle_index)->animation_state_offset != NONE)
	{
		vector3f const *forward = &vehicle->forward;
		s_animation_state *state = vehicle_animation_state_get(vehicle);
		c_animation_channel channel;
		long i;

		// Look up overlays again when the graph changes and the weapon set is known.
		if (state->graph_tag_index != vehicle->animation_graph_index && state->current_weapon_class != NONE && state->current_weapon_type != NONE)
		{
			vehicle->animation_graph_index = state->graph_tag_index;
			VEHICLE_OVERLAY(vehicle, _overlay_steering) =
				state->overlay_find_for_class(_string_id_current, _string_id_current, _animation_vehicle_steering);
			VEHICLE_OVERLAY(vehicle, _overlay_lateral_speed) =
				state->overlay_find_for_class(_string_id_current, _string_id_current, _animation_vehicle_lateral_speed);
			VEHICLE_OVERLAY(vehicle, _overlay_requested_speed) =
				state->overlay_find_for_class(_string_id_current, _string_id_current, _animation_vehicle_requested_speed);
			VEHICLE_OVERLAY(vehicle, _overlay_forward_speed) =
				state->overlay_find_for_class(_string_id_current, _string_id_current, _animation_vehicle_forward_speed);
			VEHICLE_OVERLAY(vehicle, _overlay_wheel_spin) =
				state->overlay_find_for_class(_string_id_current, _string_id_current, _animation_vehicle_wheel_spin);
			VEHICLE_OVERLAY(vehicle, _overlay_braked_wheel_spin) =
				state->overlay_find_for_class(_string_id_current, _string_id_current, _animation_vehicle_braked_wheel_spin);
			for (i = 0; i < (long)NUMBEROF(vehicle->acceleration_overlays); i++)
			{
				VEHICLE_ACCELERATION_OVERLAY(vehicle, i) = state->acceleration_overlay_get(i);
			}
		}

		// Sample steering, measured slide and both commanded and measured speed.
		if (VEHICLE_OVERLAY(vehicle, _overlay_steering).valid() &&
			state->channel_play(&channel, VEHICLE_OVERLAY(vehicle, _overlay_steering), 0))
		{
			callback(vehicle_index, render_model, &channel, vehicle->steering_angle, 0.0f, 1.0f, user);
		}
		if (VEHICLE_OVERLAY(vehicle, _overlay_lateral_speed).valid() &&
			state->channel_play(&channel, VEHICLE_OVERLAY(vehicle, _overlay_lateral_speed), 0))
		{
			vector3f left;

			cross3f(&vehicle->up, &vehicle->forward, &left);
			callback(vehicle_index, render_model, &channel,
				((left.k * linear_velocity.k + linear_velocity.j * left.j + left.i * linear_velocity.i) /
					definition->speed.maximum + 1.0f) * 0.5f,
				0.0f, 1.0f, user);
		}
		if (VEHICLE_OVERLAY(vehicle, _overlay_requested_speed).valid() &&
			state->channel_play(&channel, VEHICLE_OVERLAY(vehicle, _overlay_requested_speed), 0))
		{
			callback(vehicle_index, render_model, &channel, vehicle_speed_fraction(vehicle->speed, definition), 0.0f, 1.0f,
				user);
		}
		if (VEHICLE_OVERLAY(vehicle, _overlay_forward_speed).valid() &&
			state->channel_play(&channel, VEHICLE_OVERLAY(vehicle, _overlay_forward_speed), 0))
		{
			real speed = forward->k * linear_velocity.k;

			speed += forward->j * linear_velocity.j;
			speed += linear_velocity.i * forward->i;

			callback(vehicle_index, render_model, &channel, vehicle_speed_fraction(speed, definition), 0.0f, 1.0f, user);
		}

		// Wheel drive pauses the second spin animation under the handbrake.
		if (VEHICLE_OVERLAY(vehicle, _overlay_wheel_spin).valid() &&
			state->channel_play(&channel, VEHICLE_OVERLAY(vehicle, _overlay_wheel_spin), 0))
		{
			callback(vehicle_index, render_model, &channel, definition->wheel_spin_period > 0.0f ?
				vehicle->wheel_spin / definition->wheel_spin_period : 0.0f, 0.0f, 1.0f, user);
		}
		if (VEHICLE_OVERLAY(vehicle, _overlay_braked_wheel_spin).valid() &&
			state->channel_play(&channel, VEHICLE_OVERLAY(vehicle, _overlay_braked_wheel_spin), 0))
		{
			callback(vehicle_index, render_model, &channel, definition->wheel_spin_period > 0.0f ?
				vehicle->braked_wheel_spin / definition->wheel_spin_period : 0.0f, 0.0f, 1.0f, user);
		}

		// Use stored suspension compression for the pose.
		{
			s_graph_suspension_iterator iterator;
			c_animation_channel suspension_channel;

			while (animation_graph_next_suspension(&iterator, graph_tag_get(state->graph_tag_index)))
			{
				if (state->channel_play(&suspension_channel, iterator.animation_id, 0))
				{
					// The signed byte makes full compression (0xff) compare equal to NONE.
					char packed = ((char *)vehicle->suspension_compression)[iterator.index];

					callback(vehicle_index, render_model, &suspension_channel,
						packed == NONE ? 1.0f : (byte)packed * (1.0f / k_suspension_byte_max), 0.0f, 1.0f, user);
				}
			}
		}

		// Center each acceleration overlay at the midpoint.
		for (i = 0; i < (long)NUMBEROF(vehicle->acceleration_overlays); i++)
		{
			if (VEHICLE_ACCELERATION_OVERLAY(vehicle, i).valid())
			{
				real ratio = vehicle->smoothed_ride_acceleration[i] * 0.5f;

				ratio += 0.5f;
				ratio = PIN(ratio, 0.0f, 1.0f);

				if (state->channel_play(&channel, VEHICLE_ACCELERATION_OVERLAY(vehicle, i), 0))
				{
					callback(vehicle_index, render_model, &channel, ratio, 0.0f, 1.0f, user);
				}
			}
		}
	}
}

/* Adds the animations that follow a value of the vehicle, such as steering or wheel spin, to the node transforms. */
// @retail 0xf0f50
void __stdcall vehicle_adjust_node_orientations(long vehicle_index, dword const *node_mask, long node_count,
	real_quaternion_transform *transforms)
{
	s_vehicle_animation_sample sample;

	sample.node_count = node_count;
	sample.transforms = transforms;
	sample.node_mask = node_mask;
	vehicle_visit_animation_values(vehicle_index, vehicle_sample_animation_value, &sample);
}

/* Returns whether the tag tells AI actors to keep out of this vehicle's way. */
// @retail 0xf0f90
bool vehicle_is_ai_collision_hazard(long vehicle_index)
{
	bool result = (VEHICLE_DEFINITION_GET(VEHICLE_GET(vehicle_index))->flags >> _vehicle_ai_collision_hazard_bit) & 1;
	return result;
}

/* Turns the fixed motion of a vehicle on or off. While it is on, the vehicle has bodies of the fixed kind and the
   update leaves out the physics of the vehicle's type. A change rebuilds the bodies if the vehicle has a physics
   component. */
// @retail 0xf0fd0
void vehicle_set_fixed_motion(long vehicle_index, bool fixed_motion)
{
	if (vehicle_index != NONE)
	{
		s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
		bool was_set = ((byte)vehicle->driving_flags >> (long)_vehicle_fixed_motion_bit) & 1;

		if (fixed_motion)
		{
			((s_vehicle_driving_flags *)&vehicle->driving_flags)->has_fixed_motion = true;
		}
		else
		{
			((s_vehicle_driving_flags *)&vehicle->driving_flags)->has_fixed_motion = false;
		}
		if (was_set != fixed_motion && vehicle->physlib_component_index != NONE)
		{
			s_physlib_component *component = physlib_component_get(vehicle->physlib_component_index);
			bool was_in_world = TEST_FIELD_BIT(component->is_in_world);

			if (was_in_world)
			{
				physlib_component_remove_from_world(component);
			}
			physlib_component_release_bodies(component);
			physlib_component_build_for_object(vehicle->physlib_component_index);
			if (was_in_world)
			{
				physlib_component_add_to_world(component);
			}
		}
	}
}

// Finds the ground beneath the vehicle with at most one downward ray per tick. Any output can be NULL.
// Hover and flight vehicles cast no ray and always get the same answer as a miss.
// A miss returns the vehicle position and NONE for the indices and key.
// Later calls that tick read the unchanged cache, which can still contain an earlier hit.
// @retail 0xf1070
void vehicle_get_ground_location(
	long vehicle_index, long *surface_index, long *sector_index, point3f *point, long *object_index,
	long *bsp_key)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	s_vehicle_tag_definition *definition = VEHICLE_DEFINITION_GET(vehicle);

	switch (definition->type)
	{
	case _vehicle_differential_drive:
	case _vehicle_wheel_drive:
	case _vehicle_skating:
	case _vehicle_no_drive:
		// Record the tick before tracing. A miss also consumes this tick's query.
		if (g_game_time_globals->game_time > vehicle->ground_query_time)
		{
			s_collision_test_result collision;
			point3f origin;
			vector3f vector;

			vehicle->ground_query_time = g_game_time_globals->game_time;
			collision.material_type = NONE;
			object_get_world_position(vehicle_index, &origin);
			origin.x += g_real_math_up3d->i * k_vehicle_ground_probe_height;
			origin.y += g_real_math_up3d->j * k_vehicle_ground_probe_height;
			origin.z += g_real_math_up3d->k * k_vehicle_ground_probe_height;
			vector.i = g_real_math_down3d->i * k_vehicle_ground_probe_length;
			vector.j = g_real_math_down3d->j * k_vehicle_ground_probe_length;
			vector.k = g_real_math_down3d->k * k_vehicle_ground_probe_length;
			if (!collision_trace_line(k_collision_pathfinding_mask, &origin, &vector, NONE, NONE, &collision))
			{
				break;
			}
			vehicle->support_position = collision.point;
			vehicle->ground_surface_index = collision.surface_index;
			vehicle->ground_object_index = collision.struck_object_index;
			// The BSP key identifies the part of the collision model hit. Unless the key is NONE, its low byte selects
			// the object's node.
			vehicle->ground_bsp_key = (long)collision.bsp_key;
			if (collision.surface_index != NONE)
			{
				vehicle->ground_sector_index = pathfinding_find_contact_sector(collision.geometry_instance_index,
					collision.surface_index, collision.struck_object_index,
					(long)collision.bsp_key, &collision.point);
			}
			else
			{
				vehicle->ground_sector_index = NONE;
			}
		}

		// Read the cache even after a miss this tick.
		if (point)
		{
			*point = vehicle->support_position;
		}
		if (surface_index)
		{
			*surface_index = vehicle->ground_surface_index;
		}
		if (object_index)
		{
			*object_index = vehicle->ground_object_index;
		}
		if (bsp_key)
		{
			*bsp_key = vehicle->ground_bsp_key;
		}
		if (sector_index)
		{
			*sector_index = vehicle->ground_sector_index;
		}
		return;
	}

	// Without a usable hit, fall back to the vehicle position.
	if (point)
	{
		object_get_world_position(vehicle_index, point);
	}
	if (surface_index)
	{
		*surface_index = NONE;
	}
	if (object_index)
	{
		*object_index = NONE;
	}
	if (sector_index)
	{
		*sector_index = NONE;
	}
	if (bsp_key)
	{
		*bsp_key = NONE;
	}
}

// Returns true if the game can try to move the vehicle along with its player. Only the no-drive type is excluded.
// @retail 0xf12e0
bool vehicle_can_relocate_with_player(long vehicle_index)
{
	bool result = false;

	if (VEHICLE_DEFINITION_GET(VEHICLE_GET(vehicle_index))->type != _vehicle_no_drive)
	{
		result = true;
	}
	return result;
}

/* Returns whether the vehicle can no longer drive because it was destroyed. That holds only for flight and
   slope-sensitive skating.
   The type is read again at each test to match the original's code. */
// @retail 0xf1320
bool vehicle_is_disabled_by_damage(long vehicle_index)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	bool depleted = TEST_FIELD_BIT(VEHICLE_VITALITY_FLAGS(vehicle->vitality_flags)->body_depleted);
	s_vehicle_tag_definition *definition = VEHICLE_DEFINITION_GET(vehicle);
	bool result = false;

	if (depleted)
	{
		if ((definition->type == _vehicle_skating && definition->specific_type == _skating_slope_sensitive) || definition->type == _vehicle_flight)
		{
			result = true;
		}
	}
	return result;
}

/* How the engine's torque depends on its speed. Torque varies linearly from min_torque at rest to max_torque at
   peak_torque_scale times full engine speed, with a minimum scale of 0.001. From there the exponent shapes the way
   to the torque at full speed. Beyond both peak and full speed, the line through the values at full and twice full
   speed applies. */
struct s_vehicle_torque_curve
{
	real min_torque;
	real max_torque;
	real peak_torque_scale;
	real past_peak_torque_exponent;
	real torque_at_max_angular_velocity;
	real torque_at_2x_max_angular_velocity;
};

// One gear in the tag. Engine load blends the cruising torque curve into the loaded one.
// Shift thresholds are fractions of maximum engine speed. Both delays are in seconds.
struct s_vehicle_gear
{
	s_vehicle_torque_curve loaded;
	s_vehicle_torque_curve cruising;
	real min_time_to_upshift;
	real engine_upshift_scale;
	real gear_ratio;
	real min_time_to_downshift;
	real engine_downshift_scale;
};

CHECK_SIZE(s_vehicle_gear, 0x44);

// Finds the acceleration to reach the target velocity in the given seconds and limits its length.
// If its dot product with the target exceeds 0.0001, the squared cosine of their angle
// blends the cap from limit toward aligned_limit.
// @retail 0xf1380
void __stdcall vehicle_compute_limited_acceleration(vector3f const *current, vector3f const *target,
	vector3f *acceleration, real aligned_limit,
	real limit, real seconds)
{
	real scale;
	real dot;
	real length_squared;

	acceleration->i = target->i - current->i;
	acceleration->j = target->j - current->j;
	acceleration->k = target->k - current->k;
	scale = 1.0f / seconds;
	acceleration->i *= scale;
	// Reuse the time argument to keep the first component live across the length test.
	seconds = acceleration->i;
	acceleration->j *= scale;
	acceleration->k *= scale;
	dot = target->j * acceleration->j + target->k * acceleration->k + target->i * acceleration->i;
	if (dot > k_vehicle_alignment_threshold)
	{
		aligned_limit = dot * dot / (acceleration->k * acceleration->k + acceleration->j * acceleration->j + acceleration->i * acceleration->i) /
			(target->j * target->j + target->k * target->k + target->i * target->i) * (aligned_limit - limit) + limit;
	}
	else
	{
		aligned_limit = limit;
	}
	length_squared = acceleration->k * acceleration->k + acceleration->j * acceleration->j + acceleration->i * acceleration->i;
	if (length_squared > aligned_limit * aligned_limit)
	{
		unrounded_real factor = aligned_limit / (unrounded_real)sqrt(length_squared);

		acceleration->i = seconds * factor;
		acceleration->j *= factor;
		acceleration->k *= factor;
	}
}

/* Returns the ratio of one of the vehicle's gears, 0 for NONE. */
// @retail 0xf14f0
real vehicle_get_gear_ratio(short gear, long vehicle_index)
{
	long index = gear;

	if (index != NONE)
	{
		return VEHICLE_DEFINITION_GET(VEHICLE_GET(vehicle_index))->gears[index].gear_ratio;
	}
	return 0.0f;
}

/* Returns torque at the given engine speed. Between peak and full speed, the exponent
   applies only when interpolated torque divided by peak torque lies in [0, 1].
   Below full speed, a divisor too close to zero gives zero torque. */
// @retail 0xf15d0
real vehicle_evaluate_torque_curve(long vehicle_index, s_vehicle_torque_curve const *curve, real angular_velocity)
{
	s_vehicle_tag_definition *definition = VEHICLE_DEFINITION_GET(VEHICLE_GET(vehicle_index));
	real peak_scale = k_engine_curve_epsilon > curve->peak_torque_scale ? k_engine_curve_epsilon : curve->peak_torque_scale;
	real peak = definition->maximum_angular_velocity * peak_scale;

	if (peak > angular_velocity)
	{
		if (peak > k_engine_curve_epsilon)
		{
			return (curve->max_torque - curve->min_torque) / peak * angular_velocity + curve->min_torque;
		}
		return 0.0f;
	}
	// Beyond full speed the last two torque values set the slope.
	if (angular_velocity >= definition->maximum_angular_velocity)
	{
		real slope = (curve->torque_at_2x_max_angular_velocity - curve->torque_at_max_angular_velocity) /
			definition->maximum_angular_velocity;

		return curve->torque_at_max_angular_velocity - definition->maximum_angular_velocity * slope +
			slope * angular_velocity;
	}
	else
	{
		// Start with linear interpolation from peak torque to torque at full speed.
		real result;
		real range = definition->maximum_angular_velocity - peak;

		if ((range >= 0.0f ? range : 0.0f - range) > k_engine_minimum_curve_span)
		{
			real slope = (curve->torque_at_max_angular_velocity - curve->max_torque) / range;
			real intercept = curve->max_torque - slope * peak;

			if ((curve->max_torque >= 0.0f ? curve->max_torque : 0.0f - curve->max_torque) > k_engine_curve_epsilon)
			{
				real torque = curve->max_torque;
				real fraction = (slope * angular_velocity + intercept) / torque;

				// The exponent shapes the fall from peak torque.
				if (PIN(fraction, 0.0f, 1.0f) == fraction)
				{
					fraction = (real)pow(fraction, curve->past_peak_torque_exponent);
				}
				result = fraction * torque;
			}
			else
				result = 0.0f;
		}
		else
			result = 0.0f;
		return result;
	}
	return 0.0f;
}

/* Returns the torque of a gear at an angular velocity of the engine, blended between its cruising and loaded
   curves by the load of the engine. */
// @retail 0xf1540
real __stdcall vehicle_get_gear_torque(long vehicle_index, short gear, real angular_velocity)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	s_vehicle_gear *definition_gear = &VEHICLE_DEFINITION_GET(vehicle)->gears[gear];
	real cruising = vehicle_evaluate_torque_curve(vehicle_index, &definition_gear->cruising, angular_velocity) *
		(1.0f - vehicle->engine_load);

	return cruising + vehicle_evaluate_torque_curve(vehicle_index, &definition_gear->loaded, angular_velocity) * vehicle->engine_load;
}

/* Returns the next gear or NONE for neutral. Braking counts as zero throttle. At zero throttle,
   neutral applies below a quarter of full engine speed or without a driver after more than a second in gear,
   including time with a driver. Only wheel drive uses throttle direction and timed shifts under power. For other
   vehicles direct steering sets the gear. A maximum engine speed below 0.001 leaves the gear alone.
   braking is volatile to match the original's code. */
// @retail 0xf1740
short __stdcall vehicle_select_gear(long vehicle_index, real throttle_input)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	s_vehicle_tag_definition *definition = VEHICLE_DEFINITION_GET(vehicle);
	s_game_time_globals *time = g_game_time_globals;
	volatile bool braking;

	if (vehicle->brake_ticks && (k_brake_hold_seconds > vehicle->brake_ticks *
		time->seconds_per_tick || (vehicle->input_buttons & k_vehicle_brake_button)))
	{
		braking = true;
	}
	else
	{
		braking = false;
	}
	char current = vehicle->gear;
	short gear = current;

	if (definition->maximum_angular_velocity >= k_engine_curve_epsilon)
	{
		real throttle = braking ? 0.0f : throttle_input;
		real angular_velocity = vehicle->engine_angular_velocity;
		real ratio = PIN(angular_velocity / definition->maximum_angular_velocity, 0.0f, 1.0f);

		// At zero throttle, go to neutral at low engine speed, or without a driver after more than a second in gear.
		if (throttle == 0.0f)
		{
			if (definition->maximum_angular_velocity * k_engine_neutral_speed_fraction > angular_velocity ||
				(vehicle->driver_index == NONE && vehicle->time_in_gear_ticks * time->seconds_per_tick > k_unmanned_gear_seconds))
			{
				gear = NONE;
				goto done;
			}
		}
		else if (definition->type == _vehicle_wheel_drive)
		{
			// Choose a direction before considering a timed shift.
			if (0.0f > throttle)
			{
				if (!braking)
				{
					gear = _reverse_gear;
					goto done;
				}
			}
			else if (current < _first_forward_gear)
			{
				if (!braking)
				{
					gear = _first_forward_gear;
					goto done;
				}
			}
			else
			{
				s_vehicle_gear *definition_gear = &definition->gears[current];

				// Require sustained engine speed and enough throttle for a higher gear.
				if (vehicle->upshift_ticks * time->seconds_per_tick > definition_gear->min_time_to_upshift && throttle >= ratio &&
					ratio > definition_gear->engine_upshift_scale)
				{
					long higher = current + 1;
					if (higher < _first_forward_gear)
					{
						higher = _first_forward_gear;
					}
					else if (higher > definition->gear_count - 1)
					{
						higher = definition->gear_count - 1;
					}
					gear = (short)higher;
				}
				if (vehicle->downshift_ticks * time->seconds_per_tick > definition_gear->min_time_to_downshift &&
					definition_gear->engine_downshift_scale > ratio)
				{
					if (gear <= _reverse_gear)
					{
						gear = _first_forward_gear;
						goto done;
					}
					long lower = current - 1;

					gear = (short)PIN(lower, _first_forward_gear, definition->gear_count - 1);
				}
			}
		}
	}
done:
	return gear;
}

bool vehicle_is_braking(long vehicle_index);

/* Updates engine load, gear and speed for one tick. Load follows the difference between throttle and relative
   engine speed. Braking and shifts in progress count as zero throttle. Shifts take 0.05 seconds rounded down
   to whole ticks, at least one tick. Leaving neutral or crossing between forward and nonforward gears is immediate.
   Does nothing if the maximum engine speed is at most 0.001. */
// @retail 0xf1950
void __stdcall vehicle_update_engine(long vehicle_index, real throttle_input, short new_gear)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	s_vehicle_tag_definition *definition = VEHICLE_DEFINITION_GET(vehicle);

	if (definition->maximum_angular_velocity > k_engine_curve_epsilon)
	{
		real throttle = !vehicle->shift_ticks && !vehicle_is_braking(vehicle_index) ? throttle_input : 0.0f;

		// Wheel feedback uses the pre-shift ratio. Engine load compares throttle with normalized engine speed,
		// which engine_speed_fraction holds once the clamped speed is divided by the maximum.
		real gear_ratio = vehicle_get_gear_ratio(vehicle->gear, vehicle_index);
		real engine_speed_fraction;

		if (definition->maximum_angular_velocity * k_engine_load_speed_lower_limit > vehicle->engine_angular_velocity)
		{
			engine_speed_fraction = definition->maximum_angular_velocity * k_engine_load_speed_lower_limit;
		}
		else if (vehicle->engine_angular_velocity > definition->maximum_angular_velocity * k_engine_load_speed_limit)
		{
			engine_speed_fraction = definition->maximum_angular_velocity * k_engine_load_speed_limit;
		}
		else
		{
			engine_speed_fraction = vehicle->engine_angular_velocity;
		}
		engine_speed_fraction /= definition->maximum_angular_velocity;

		bool crosses_forward_boundary = new_gear != (long)(char)k_no_pending_gear && (new_gear >= _first_forward_gear) != (vehicle->gear >= _first_forward_gear);

		vehicle->engine_load += (throttle - engine_speed_fraction) * (g_game_time_globals->seconds_per_tick * k_engine_load_rate);
		vehicle->engine_load = PIN(vehicle->engine_load, 0.0f, 1.0f);

		// Shift immediately out of neutral or between a forward gear and reverse or neutral.
		if (crosses_forward_boundary || (vehicle->gear == NONE && new_gear != vehicle->gear))
		{
			vehicle->gear = (char)new_gear;
			vehicle->pending_gear = (char)k_no_pending_gear;
			vehicle->time_in_gear_ticks = 0;
			vehicle->upshift_ticks = 0;
			vehicle->shift_ticks = 0;
			vehicle->downshift_ticks = 0;
		}
		else if (vehicle->pending_gear == (char)k_no_pending_gear && new_gear == vehicle->gear)
		{
			// Count consecutive ticks beyond each shift threshold.
			vehicle->shift_ticks = 0;
			vehicle->time_in_gear_ticks = (byte)MIN(vehicle->time_in_gear_ticks + 1, (long)k_vehicle_counter_max);
			if (vehicle->gear >= _reverse_gear)
			{
				s_vehicle_gear *definition_gear = &definition->gears[vehicle->gear];

				if (engine_speed_fraction > definition_gear->engine_upshift_scale)
				{
					vehicle->upshift_ticks = (byte)MIN(vehicle->upshift_ticks + 1, (long)k_vehicle_counter_max);
				}
				else
				{
					vehicle->upshift_ticks = 0;
				}
				if (definition_gear->engine_downshift_scale > engine_speed_fraction)
				{
					vehicle->downshift_ticks = (byte)MIN(vehicle->downshift_ticks + 1, (long)k_vehicle_counter_max);
				}
				else
				{
					vehicle->downshift_ticks = 0;
				}
			}
		}
		else
		{
			// Other shifts keep the current gear until their delay elapses.
			long delay = real_truncate(g_game_time_globals->ticks_per_second * k_gear_shift_seconds);

			if (delay <= 1)
			{
				delay = 1;
			}
			if (!vehicle->shift_ticks)
			{
				vehicle->pending_gear = (char)new_gear;
				vehicle->shift_ticks = 1;
			}
			else if (vehicle->shift_ticks == delay)
			{
				vehicle->gear = vehicle->pending_gear;
				vehicle->pending_gear = (char)k_no_pending_gear;
				vehicle->time_in_gear_ticks = 0;
				vehicle->upshift_ticks = 0;
				vehicle->shift_ticks = 0;
				vehicle->downshift_ticks = 0;
			}
			else
			{
				vehicle->shift_ticks++;
			}
		}
		if (vehicle->gear >= _reverse_gear)
		{
			/* Wheel load uses the ratio from before the shift, even when the engine now uses the new gear. */
			real torque = vehicle_get_gear_torque(vehicle_index, vehicle->gear, vehicle->engine_angular_velocity);
			real angular_velocity = vehicle->engine_angular_velocity +
				(vehicle->load_torque * gear_ratio + torque) / definition->engine_inertia * g_game_time_globals->seconds_per_tick;

			vehicle->engine_angular_velocity = angular_velocity;
			vehicle->engine_angular_velocity = PIN(angular_velocity,
				definition->maximum_angular_velocity * k_engine_minimum_speed_fraction,
				definition->maximum_angular_velocity * k_engine_maximum_speed_fraction);
		}
		else
		{
			vehicle->engine_angular_velocity *= k_engine_neutral_speed_decay;
		}
	}
}

/* Saves the torque from the wheels for the next engine update. Resets the upshift timer to zero
   when no contact touches the ground. */
// @retail 0xf1c80
void vehicle_update_engine_feedback(long vehicle_index, s_vehicle_physics_state *state)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	long count;
	long i;

	vehicle->load_torque = state->engine_load_torque;
	count = state->definition->contact_count;
	for (i = 0; i < count; i++)
	{
		if (state->contacts[i].touching)
		{
			return;
		}
	}
	vehicle->upshift_ticks = 0;
}

void vehicle_update_idle_timer(long vehicle_index);

// Moves a vehicle with a differential drive for one tick. It steers by driving its two sides at different speeds,
// the left side through the even contacts and the right side through the odd ones.
// When the normalized turn is 1 or -1, the two speeds are equal and opposite. In neutral both are zero.
// @retail 0xf1cd0
void __stdcall vehicle_update_differential_drive(long vehicle_index, s_vehicle_physics_state *state)
{
	real dt = g_game_time_globals->seconds_per_tick;
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	s_vehicle_tag_definition *definition = VEHICLE_DEFINITION_GET(vehicle);
	real magnitude = (real)sqrt(vehicle->throttle * vehicle->throttle + vehicle->steering * vehicle->steering +
		vehicle->lift_input * vehicle->lift_input);
	real maximum_turn = k_vehicle_limit_epsilon > definition->slide.maximum
		? k_vehicle_limit_epsilon : definition->slide.maximum;
	real turn = vehicle->turn / maximum_turn;
	// Gear selection and the engine take separate copies of the same throttle.
	real gear_throttle = MIN(magnitude, 1.0f);
	real engine_throttle = MIN(magnitude, 1.0f);
	real drive_speed;
	real speed_magnitude;
	real left_speed;
	real right_speed;
	long i;

	vehicle_update_engine(vehicle_index, engine_throttle, vehicle_select_gear(vehicle_index, gear_throttle));
	short gear = vehicle->gear;
	if (gear == NONE)
		drive_speed = 0.0f;
	else
		drive_speed = vehicle_get_gear_ratio(gear, vehicle_index) * VEHICLE_GET(vehicle_index)->engine_angular_velocity;
	speed_magnitude = drive_speed >= 0.0f ? drive_speed : 0.0f - drive_speed;

	left_speed = (1.0f - (turn >= 0.0f ? turn : 0.0f - turn)) * drive_speed - speed_magnitude * turn;
	right_speed = (1.0f - (turn >= 0.0f ? turn : 0.0f - turn)) * drive_speed + speed_magnitude * turn;
	for (i = 0; i < state->definition->contact_count; i++)
	{
		state->contacts[i].speed = (i & 1) ? right_speed : left_speed;
	}
	/* Wrap each side's spin to the animation period. A large reverse step can leave a negative remainder.
	   Periods at or below 0.001 reset the spin to zero. */
	vehicle->left_wheel_spin += left_speed * dt;
	vehicle->left_wheel_spin = definition->wheel_spin_period > k_wheel_spin_minimum_period ?
		(real)fmod(vehicle->left_wheel_spin > 0.0f ? vehicle->left_wheel_spin : vehicle->left_wheel_spin + definition->wheel_spin_period,
			definition->wheel_spin_period) : 0.0f;
	vehicle->right_wheel_spin += right_speed * dt;
	vehicle->right_wheel_spin = definition->wheel_spin_period > k_wheel_spin_minimum_period ?
		(real)fmod(vehicle->right_wheel_spin > 0.0f ? vehicle->right_wheel_spin : vehicle->right_wheel_spin + definition->wheel_spin_period,
			definition->wheel_spin_period) : 0.0f;
	vehicle_apply_physics_step(vehicle_index, state, vehicle_get_parking_brake_strength(vehicle_index), NULL, NULL);
	vehicle_update_engine_feedback(vehicle_index, state);
	vehicle_update_idle_timer(vehicle_index);
}

void vehicle_update_brake_timer(long vehicle_index);

// Advances and wraps wheel spin in either direction. Periods at or below 0.001 reset it to zero.
PRIVATE inline void vehicle_wheel_spin_wrap(real *spin, real delta, real const *period)
{
	*spin += delta;
	*spin = *period > k_wheel_spin_minimum_period ? (real)fmod(*spin, *period) : 0.0f;
	if (0.0f > *spin)
	{
		*spin += *period;
	}
}

// Builds the contact's world transform by turning its axes about the vehicle's up axis. The transform keeps the
// vehicle's origin. The contact's own place stays in base.position.
// The quaternion takes the sine and cosine of half the steering angle.
PRIVATE inline void vehicle_contact_steer(s_vehicle_physics_state *state, s_friction_point *contact, real sine,
	real cosine, quaternionf *rotation)
{
	rotation->i = 0.0f;
	rotation->j = 0.0f;
	rotation->k = sine;
	rotation->w = cosine;
	matrix3x3_from_quaternion(&contact->base.matrix.rotation, rotation);
	contact->base.matrix.position.x = 0.0f;
	contact->base.matrix.position.y = 0.0f;
	contact->base.matrix.position.z = 0.0f;
	contact->base.matrix.scale = 1.0f;
	matrix4x3_concatenate(&state->matrix, &contact->base.matrix, &contact->base.matrix);
}

// Updates the drive, brakes and steering of a vehicle that steers with its wheels.
// Powered contacts measure slip against drive speed. Free wheels roll with the ground.
// At braking or locked contacts, friction opposes all motion along the surface.
// @retail 0xf1f80
void __stdcall vehicle_update_wheel_drive(long vehicle_index, s_vehicle_physics_state *state)
{
	real dt = g_game_time_globals->seconds_per_tick;
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	s_vehicle_tag_definition *definition = VEHICLE_DEFINITION_GET(vehicle);
	real half_angle = vehicle->steering_angle * 0.5f;
	real cosine = (real)cos(half_angle);
	real sine = (real)sin(half_angle);
	bool braking;
	real drive_speed;
	long i;

	vehicle_update_brake_timer(vehicle_index);

	// The brake test repeats the lookups here to match the original's code.
	if (VEHICLE_GET(vehicle_index)->brake_ticks && (k_brake_hold_seconds > VEHICLE_GET(vehicle_index)->brake_ticks *
		g_game_time_globals->seconds_per_tick ||
		(VEHICLE_GET(vehicle_index)->input_buttons & k_vehicle_brake_button)))
	{
		braking = true;
	}
	else
	{
		braking = false;
	}

	real throttle = vehicle->throttle >= 0.0f ? vehicle->throttle : 0.0f - vehicle->throttle;

	// Braking locks the contacts and zeros drive speed even if the engine keeps turning.
	vehicle_update_engine(vehicle_index, throttle, vehicle_select_gear(vehicle_index, vehicle->throttle));
	if (braking)
	{
		drive_speed = 0.0f;
	}
	else
	{
		short gear = vehicle->gear;
		real gear_speed;

		if (gear == NONE)
		{
			gear_speed = 0.0f;
		}
		else
		{
			gear_speed = vehicle_get_gear_ratio(gear, vehicle_index) * VEHICLE_GET(vehicle_index)->engine_angular_velocity;
		}
		drive_speed = gear_speed;
	}
	for (i = 0; i < state->definition->contact_count; i++)
	{
		// Each contact can steer with the wheels, against them, or stay straight.
		s_friction_point_definition *contact_definition = &state->definition->friction_points[i];
		s_friction_point *contact = &state->contacts[i];
		quaternionf rotation;
		bool steers_with_input = TEST_FIELD_BIT((contact_definition->flag_bits >> _contact_steers_with_input_bit) & 1);
		bool steers_against_input = TEST_FIELD_BIT((contact_definition->flag_bits >> _contact_steers_against_input_bit) & 1);

		state->contacts[i].speed = drive_speed;
		if (braking)
		{
			contact->locked = true;
		}
		if (steers_with_input)
		{
			vehicle_contact_steer(state, contact, sine, cosine, &rotation);
		}
		else if (steers_against_input)
		{
			vehicle_contact_steer(state, contact, 0.0f - sine, cosine, &rotation);
		}
		else
		{
			contact->base.matrix.rotation = state->matrix.rotation;
		}
	}
	vehicle_apply_physics_step(vehicle_index, state, vehicle_get_parking_brake_strength(vehicle_index), NULL, NULL);
	vehicle_update_engine_feedback(vehicle_index, state);
	vehicle_update_idle_timer(vehicle_index);

	// Drive speed advances both spins unless the handbrake holds the second still.
	real spin = drive_speed * dt;

	vehicle_wheel_spin_wrap(&vehicle->wheel_spin, spin, &definition->wheel_spin_period);
	if (!(TEST_FIELD_BIT(VEHICLE_DRIVING_FLAGS(vehicle->driving_flags)->is_handbrake_engaged)))
	{
		vehicle_wheel_spin_wrap(&vehicle->braked_wheel_spin, spin, &definition->wheel_spin_period);
	}
}

// Scales the turn limit of the _hover_turn_boost subtype while its turn boost button is held. The bank limit stays.
real g_vehicle_hover_turn_boost_scale = 2.5f;

#define ABSOLUTE(n) ((n) >= 0.0f ? (n) : 0.0f - (n))

PRIVATE inline void vehicle_turn_about(vector3f const *axis, real sine, real cosine, vector3f *vector);

/* Moves a hover vehicle for one tick. The driver's chosen heading and world up define the thrust
   axes before banking. Crouch commands descent and takes priority over the brake, which commands
   ascent. Friction slows motion on idle axes. Torque turns and banks the vehicle. */
// @retail 0xf2360
void __stdcall vehicle_apply_hover_thrust(long vehicle_index, s_vehicle_physics_state *state)
{
	real dt = g_game_time_globals->seconds_per_tick;
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	s_vehicle_tag_definition const *definition = VEHICLE_DEFINITION_GET(vehicle);
	real traction = definition->traction;
	real scale = TEST_FIELD_BIT(VEHICLE_DRIVING_FLAGS(vehicle->driving_flags)->is_boosting) ?
		((definition->unit.boost.boost_peak_power - 1.0f) * unit_get_boost_fraction(vehicle_index)) + 1.0f : 1.0f;
	real maximum_speed = definition->speed.maximum * scale;
	vector3f const *forward = &vehicle->facing_goal;
	vector3f linear_velocity;
	vector3f angular_velocity;

	object_root_read_velocities(vehicle_index, &linear_velocity, &angular_velocity);
	if (TEST_FIELD_BIT(VEHICLE_UNIT_FLAGS(vehicle->state_flags)->is_crouching))
		vehicle->lift_input = -1.0f;
	else if (vehicle->input_buttons & k_vehicle_brake_button)
		vehicle->lift_input = 1.0f;

	// Forward and reverse limits set the lift target. Slide rates and limits govern the approach.
	real lift_input = vehicle->lift_input;
	real requested_lift = (0.0f > lift_input ? definition->speed.negative_limit : definition->speed.maximum) * lift_input;
	vehicle_approach(&vehicle->lift_speed, &definition->slide, requested_lift, dt);

	real speed = vehicle->speed * scale;
	real speed_fraction = PIN(speed, -maximum_speed, maximum_speed) / maximum_speed;
	real slide_fraction = PIN(vehicle->turn, -maximum_speed, maximum_speed) / maximum_speed;
	real lift_fraction = PIN(vehicle->lift_speed, -maximum_speed, maximum_speed) / maximum_speed;

	// Weight each axis by the square of the requested speed fraction.
	vector3f drive_force;
	vector3f_assign(&drive_force, (speed_fraction * speed_fraction), (slide_fraction * slide_fraction), (lift_fraction * lift_fraction));
	vector3f_scale(&drive_force, vehicle->driver_power, &drive_force);
	vector3f up;
	vector3f_assign(&up, -forward->k * forward->i, -forward->k * forward->j, 1.0f - forward->k * forward->k);
	if (normalize3d(&up) == 0.0f)
		vector3f_assign(&up, 1.0f, 0.0f, 0.0f);

	vector3f left;
	cross3f_staged(&up, forward, &left);

	// Convert the three speed errors to a world force.
	real forward_speed = dot3f(&linear_velocity, forward);
	real lift_speed = dot3f(&linear_velocity, &up);
	real slide_speed = dot3f(&linear_velocity, &left);
	drive_force.i = (speed - forward_speed) * drive_force.i * traction * state->mass;
	drive_force.j = (vehicle->turn - slide_speed) * drive_force.j * traction * state->mass;
	drive_force.k = (vehicle->lift_speed - lift_speed) * drive_force.k * traction * state->mass;
	vector3f force;
	force.i = (forward->i * drive_force.i + up.i * drive_force.k) + left.i * drive_force.j;
	force.j = (forward->j * drive_force.i + up.j * drive_force.k) + left.j * drive_force.j;
	force.k = (forward->k * drive_force.i + up.k * drive_force.k) + left.k * drive_force.j;

	// On idle axes, limit friction by the speed that remains. The first call works out the scale for all later ones.
	static real brake_scale = g_game_time_globals->ticks_per_second * k_hover_idle_brake_fraction;

	if (vehicle->speed == 0.0f)
	{
		real sign = forward_speed > 0.0f ? 1.0f : -1.0f;
		real magnitude = ABSOLUTE(forward_speed);
		real friction = -(definition->idle_friction_scale * ABSOLUTE(definition->speed.deceleration) * sign * traction);
		real limit = magnitude * brake_scale;
		friction = PIN(friction, -limit, limit);
		vector3f push;
		vector3f_scale(forward, friction * state->mass, &push);
		vector3f_add(&force, &push, &force);
	}
	if (vehicle->turn == 0.0f)
	{
		real sign = slide_speed > 0.0f ? 1.0f : -1.0f;
		real magnitude = ABSOLUTE(slide_speed);
		real friction = -(definition->idle_friction_scale * ABSOLUTE(definition->slide.deceleration) * sign);
		real limit = magnitude * brake_scale;
		friction = PIN(friction, -limit, limit);
		friction *= state->mass;
		vector3f push;
		vector3f_scale(&left, friction, &push);
		vector3f_add(&force, &push, &force);
	}
	if (vehicle->lift_speed == 0.0f)
	{
		real sign = lift_speed > 0.0f ? 1.0f : -1.0f;
		real magnitude = ABSOLUTE(lift_speed);
		real friction = -(definition->idle_friction_scale * ABSOLUTE(definition->slide.deceleration) * sign);
		real limit = magnitude * brake_scale;
		friction = PIN(friction, -limit, limit);
		friction *= state->mass;
		vector3f push;
		vector3f_scale(&up, friction, &push);
		vector3f_add(&force, &push, &force);
	}

	// Sideways drift and the requested forward and sideways speeds determine the bank.
	real turn_torque_gain = definition->turn_torque_scale * k_hover_torque_gain_scale;
	real maximum_turn_rate = k_hover_turn_limit;
	real maximum_bank = k_half_pi;
	if (definition->specific_type == _hover_turn_boost)
	{
		if (vehicle->input_buttons & k_vehicle_turn_boost_button)
			maximum_turn_rate *= g_vehicle_hover_turn_boost_scale;
		maximum_bank = k_unit_eighth_turn;
	}

	vector2f forward2d, velocity2d;
	forward2d.xy = forward->xy;
	velocity2d.xy = linear_velocity.xy;
	real slide_ratio = k_vehicle_limit_epsilon > definition->slide.maximum
		? 0.0f : (real)(vehicle->turn / fabs(definition->slide.maximum));
	real speed_ratio = k_vehicle_limit_epsilon > maximum_speed
		? 0.0f : speed / maximum_speed;
	real bank_factor = MAX(0.0f, ABSOLUTE(speed_ratio) - ABSOLUTE(slide_ratio));
	real turn_bank = (real)(cross_product2d(&forward2d, &velocity2d) / fabs(maximum_speed) * bank_factor * maximum_bank);
	real slide_bank = slide_ratio * maximum_bank * -k_hover_slide_bank_scale;
	real bank;
	if (ABSOLUTE(slide_bank) > maximum_bank * k_hover_slide_bank_threshold)
		bank = 0.0f > slide_bank ? MIN(slide_bank, turn_bank) : MAX(slide_bank, turn_bank);
	else
		bank = ABSOLUTE(turn_bank) > ABSOLUTE(slide_bank) ? turn_bank : slide_bank;
	bank = PIN(bank, -maximum_bank, maximum_bank);
	real cosine = (real)cos(bank);
	vehicle_turn_about(forward, (real)(sin(bank)), cosine, &up);

	// Use angular velocity error to turn toward the banked target.
	{
		transform4x3f current;
		transform4x3f desired;
		transform4x3f relative;
		quaternionf rotation;
		real angle;
		vector3f axis;
		current.scale = 1.0f;
		current.forward = vehicle->forward;
		cross3f(&vehicle->up, &vehicle->forward, &current.left);
		current.up = vehicle->up;
		real_point3d_set(&current.position, 0.0f, 0.0f, 0.0f);
		desired.scale = 1.0f;
		desired.forward = *forward;
		cross3f(&up, forward, &desired.left);
		desired.up = up;
		real_point3d_set(&desired.position, 0.0f, 0.0f, 0.0f);
		matrix4x3_invert(&current, &current);
		matrix4x3_concatenate(&desired, &current, &relative);
		quaternion_from_matrix3x3(&relative.rotation, &rotation);
		quaternion_get_angle_and_axis(&rotation, &angle, &axis);

		real target_turn_rate = angle * maximum_turn_rate * k_hover_turn_scale;
		target_turn_rate = PIN(target_turn_rate, -maximum_turn_rate, maximum_turn_rate);
		vector3f torque;
		vector3f_assign(&torque, axis.i * target_turn_rate - vehicle->angular_velocity.i,
			axis.j * target_turn_rate - vehicle->angular_velocity.j,
			axis.k * target_turn_rate - vehicle->angular_velocity.k);
		real turn_scale = turn_torque_gain * state->mass;
		torque.i *= turn_scale;
		torque.j *= turn_scale;
		torque.k *= turn_scale;
		vector3f_scale(&force, vehicle->driver_power, &force);
		vector3f_scale(&torque, vehicle->driver_power, &torque);
		vehicle_apply_physics_step(vehicle_index, state, 0.0f, &force, &torque);
	}
}

// The first two components of the shared zero array serve as a 2D point.
point2f *g_real_math_zero_vector2d = (point2f *)g_real_math_zero_components;

/* Returns how far an angle points ahead: 1 straight ahead, 0 at a right angle, -1 straight behind. Returns a
   double to match the original's code. */
PRIVATE inline double vehicle_angle_fraction(real angle)
{
	return (k_half_pi - fabsf(angle)) * k_inverse_vehicle_right_angle;
}

/* the sign of a real as an integer; a macro to match the original's code */
#define SIGN(n) ((n) != 0.0f ? (0.0f > (n) ? -1 : 1) : 0)

/* Returns the dot product of two vectors, added up in the order that matches the original's code. */
PRIVATE inline real vehicle_dot(vector3f const *first, vector3f const *second)
{
	return first->i * second->i + (first->j * second->j + first->k * second->k);
}

/* Scales and rotates a vector into out and returns out, which may be the vector itself. It is
   matrix4x3_turn_and_scale_vector once more, here as an inline function to match the original's code. */
static inline vector3f *matrix_rotate_vector(transform4x3f const *matrix, vector3f const *vector, vector3f *out)
{
	real x = vector->i;
	real y = vector->j;
	real z = vector->k;

	if (matrix->scale != 1.0f)
	{
		x = matrix->scale * x;
		y = matrix->scale * y;
		z = matrix->scale * z;
	}
	out->i = matrix->up.i * z + matrix->left.i * y + matrix->forward.i * x;
	out->j = matrix->up.j * z + matrix->left.j * y + matrix->forward.j * x;
	out->k = matrix->up.k * z + matrix->left.k * y + matrix->forward.k * x;
	return out;
}

/* Holds a value between two bounds. vehicle_update_skating_physics uses this in some places and PIN in
   others to match the original's code. */
PRIVATE inline real vehicle_pin(real value, real lower, real upper)
{
	return PIN(value, lower, upper);
}

// The next two records are a view of s_vehicle_physics_state from its matrix on. The skating calculation reads the
// matrix and the inertia through it to match the original's code.
struct s_vehicle_state_inertia
{
	matrix3x3 tensor;
	point3f mass_center;
	real mass;
};

struct s_vehicle_state_body
{
	transform4x3f matrix;
	s_vehicle_state_inertia inertia;
};

CHECK_OFFSET(s_vehicle_state_body, inertia.tensor, 0x34);
CHECK_OFFSET(s_vehicle_state_body, inertia.mass, 0x64);

#define VEHICLE_BODY(state) ((s_vehicle_state_body *)&(state)->matrix)

/* Moves and steers a skating vehicle for one tick and updates its grip. Less grip weakens thrust and steering
   but gives the driver more control over tilt. Driver power scales all drive forces and torques. At about
   102 degrees of tilt they cut out. Ground forces and grip updates continue. */
// @retail 0xf3010
void __stdcall vehicle_update_skating_physics(long vehicle_index, s_vehicle_physics_state *state, real heading_error)
{
	real dt = game_time_step();
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	real driver_power_scale = vehicle->driver_power;
	s_vehicle_tag_definition const *definition = VEHICLE_DEFINITION_GET(vehicle);
	vector3f force = *g_real_math_zero_vector3d;
	vector3f torque = *g_real_math_zero_vector3d;
	vector3f linear_velocity;
	vector3f angular_velocity;

	object_root_read_velocities(vehicle_index, &linear_velocity, &angular_velocity);
	if (vehicle->up.k > -k_skating_inversion_limit)
	{
		// Express the stick in vehicle axes using the horizontal aim direction.
		vector3f local_velocity;
		world_vector_to_listener(&VEHICLE_BODY(state)->matrix, &linear_velocity, &local_velocity);

		vector2f aim;
		vector2f_assign(&aim, vehicle->facing_goal.i, vehicle->facing_goal.j);
		normalize2d(&aim.xy);
		vector2f facing;
		vector2f_assign(&facing, vehicle->forward.i, vehicle->forward.j);
		normalize2d(&facing.xy);
		vector3f throttle;
		throttle.i = dot_product2d_stepwise(&aim, &facing) * vehicle->throttle - cross_product2d(&facing, &aim) * vehicle->steering;
		throttle.j = dot_product2d_stepwise(&aim, &facing) * vehicle->steering + cross_product2d(&facing, &aim) * vehicle->throttle;
		throttle.k = 0.0f;

		if (vehicle->skating.motion.traction.fraction > 0.0f)
		{
			// Blend the forward and sideways speed limits according to the stick direction in vehicle axes.
			word flags = vehicle->skating.status.flags;
			real scale = 1.0f;
			if (field_bit_test(flags, _vehicle_boosting_bit))
				scale = (definition->unit.boost.boost_peak_power - 1.0f) * unit_get_boost_fraction(vehicle_index) + 1.0f;
			real angle = (real)atan2(throttle.j, throttle.i);
			real forward_part = vehicle_angle_fraction(angle);
			real forward_amount = (real)fabs(forward_part);
			real side_part = (1.0f - forward_amount) * (angle > 0.0f ? 1.0f : -1.0f);
			real side_amount = (real)fabs(side_part);
			bool ahead = forward_part > 0.0f;
			bool leftward = side_part > 0.0f;
			real forward_speed = ahead ? definition->speed.maximum : definition->speed.negative_limit;
			real side_speed = leftward ? definition->slide.maximum : definition->slide.negative_limit;

			if (definition->specific_type == _skating_slope_sensitive)
			{
				/* The slope-sensitive kind lowers each speed limit by up to 33 percent where the vehicle's own axis points
				   uphill in the chosen direction and raises it as much where that axis points downhill. */
				// The planar helpers take vector2f. The xy member of vector3f is a point2f.
				real pitch = (real)atan2(VEHICLE_BODY(state)->matrix.forward.k, magnitude2d((vector2f const *)&VEHICLE_BODY(state)->matrix.forward));
				real roll = (real)atan2(VEHICLE_BODY(state)->matrix.left.k, magnitude2d((vector2f const *)&VEHICLE_BODY(state)->matrix.left));
				real pitch_slope = MIN((pitch * k_skating_slope_scale) * (pitch * k_skating_slope_scale), 1.0f);
				real roll_slope = MIN((roll * k_skating_slope_scale) * (roll * k_skating_slope_scale), 1.0f);
				/* The slopes are squares, so ABSOLUTE changes nothing; it matches the original's code. */
				real pitch_loss = ABSOLUTE(pitch_slope);
				forward_speed -= (ahead == (pitch > 0.0f)
					? 1.0f : -1.0f) * pitch_loss * forward_speed * k_skating_slope_speed_fraction;
				real roll_loss = ABSOLUTE(roll_slope);
				side_speed -= (leftward == (roll > 0.0f)
					? 1.0f : -1.0f) * roll_loss * side_speed * k_skating_slope_speed_fraction;
			}

			/* The parentheses match the original's code. */
			real speed = (side_speed * side_amount) + (forward_speed * forward_amount);
			if (field_bit_test(flags, _vehicle_braking_bit))
				speed *= k_skating_brake_speed_scale;
			speed *= scale;

			// The requested acceleration is the missing velocity over dt, in vehicle axes until the rotation below.
			// Grip and damage limit it, as does a heading error over 45 degrees during contact.
			vector3f desired;
			vector3f_assign(&desired, speed * throttle.i, speed * throttle.j, 0.0f);
			vector3f requested_acceleration;
			vector2d_from_points2d(&local_velocity.xy, &desired.xy, &requested_acceleration.xy);
			planar_scale((vector2f const *)&requested_acceleration, 1.0f / dt, (vector2f *)&requested_acceleration);
			requested_acceleration.k = 0.0f;

			bool pushing = vehicle->throttle != 0.0f || vehicle->steering != 0.0f;
			/* With idle controls the requested acceleration opposes the motion, so its negative gives the direction
			   of motion. That direction blends the forward and sideways deceleration limits. */
			real push_angle = pushing ? (real)atan2(desired.j, desired.i) : (real)atan2(-requested_acceleration.j, -requested_acceleration.i);
			real push_forward = (real)fabs(vehicle_angle_fraction(push_angle));
			/* a variable of its own to match the original's code */
			real push_side_part = (1.0f - push_forward) * (push_angle > 0.0f ? 1.0f : -1.0f);
			real push_side = (real)fabs(push_side_part);
			real forward_limit = pushing ? definition->speed.acceleration : definition->speed.deceleration;
			real side_limit = pushing ? definition->slide.acceleration : definition->slide.deceleration;
			real limit = side_limit * push_side + forward_limit * push_forward;
			if (vehicle->skating.status.contact_ticks > 0 && fabs(heading_error) > k_unit_eighth_turn)
				limit *= 1.0f - MIN(vehicle->skating.status.contact_ticks * k_skating_turn_loss_per_tick, k_skating_turn_loss_limit);
			/* The pointer matches the original's code. */
			vector3f *acceleration = &requested_acceleration;
			vector3f_limit_length(acceleration, limit * scale);
			if (vehicle->skating.status.damage_flags & k_skating_half_acceleration)
				vector3f_scale(&requested_acceleration, 0.5f, &requested_acceleration);
			else if (vehicle->skating.status.damage_flags & k_skating_reduced_acceleration)
				vector3f_scale(&requested_acceleration, k_skating_damaged_acceleration_scale, &requested_acceleration);

			matrix_rotate_vector(&VEHICLE_BODY(state)->matrix, &requested_acceleration, &requested_acceleration);
			vector3f_add_scaled(&force, &requested_acceleration, VEHICLE_BODY(state)->inertia.mass * vehicle->skating.motion.traction.fraction, &force);
		}
		if (vehicle->skating.motion.traction.fraction > 0.0f)
		{
			// With grip, apply yaw torque about the vehicle up axis.
			real turn_rate;
			real maximum_yaw_acceleration;
			if (definition->specific_type != _skating_slope_sensitive && definition->specific_type != _skating_blended_turn_2 &&
				definition->specific_type != _skating_blended_turn_3)
			{
				turn_rate = dot3f(&vehicle->up, &vehicle->angular_velocity);
				maximum_yaw_acceleration = k_unit_half_turn;
			}
			else
			{
				turn_rate = (dot3f(&vehicle->up, &vehicle->angular_velocity) + vehicle->angular_velocity.k) * 0.5f;
				maximum_yaw_acceleration = k_skating_blended_yaw_acceleration;
				if ((heading_error > 0.0f) != (turn_rate > 0.0f))
				{
					real magnitude = ABSOLUTE(turn_rate);
					maximum_yaw_acceleration = (PIN(magnitude, k_unit_eighth_turn, k_unit_half_turn) - k_unit_eighth_turn)
						* k_skating_counterturn_scale + k_skating_blended_yaw_acceleration;
				}
			}
			// Take the fastest yaw rate that can still stop at the target. Close to it, request half the error per
			// tick.
			real rate = (real)(sqrt(fabs(heading_error) * maximum_yaw_acceleration * 2.0f) * SIGN(heading_error));
			if (SIGN(heading_error) == SIGN(rate) && ABSOLUTE(heading_error) < ABSOLUTE(rate) * dt * 2.0f)
				rate = heading_error / dt * 0.5f;
			// Convert the target yaw rate to the acceleration needed to reach it in one tick, then limit that.
			/* two statements to match the original's code */
			rate = (rate - turn_rate) / dt;
			rate = vehicle_pin(rate, -maximum_yaw_acceleration, maximum_yaw_acceleration);
			vector3f_add_scaled(&torque, &vehicle->up, VEHICLE_BODY(state)->inertia.tensor.up.k * rate *
				vehicle->skating.motion.traction.fraction, &torque);
		}

		// Less grip gives the driver more tilt control. While its up axis points above the horizon, the vehicle also
		// levels itself. Stick input that agrees with the correction for lean and lean rate counts for more.
		if (1.0f > vehicle->skating.motion.traction.fraction)
		{
			vector3f left;
			cross3f_staged(&vehicle->up, &vehicle->forward, &left);
			vector2f tilt, forward2d, left2d;
			tilt.xy = *g_real_math_zero_vector2d;
			forward2d.xy = vehicle->forward.xy;
			left2d.xy = left.xy;
			normalize2d(&forward2d.xy);
			normalize2d(&left2d.xy);
			if (vehicle->up.k > 0.0f)
			{
				vector2f lean;
				vector2f_assign(&lean, dot_product2d((vector2f const *)&vehicle->up, &forward2d), dot_product2d((vector2f const *)&vehicle->up, &left2d));
				vector2f lean_rate;
				lean_rate.i = dot_product2d((vector2f const *)&vehicle->angular_velocity, &left2d);
				lean_rate.j = 0.0f - dot_product2d((vector2f const *)&vehicle->angular_velocity, &forward2d);
				vector2f error;
				error.xy = *g_real_math_zero_vector2d;
				error.i -= lean.i;
				error.j -= lean.j;
				// Subtract half a second of the current lean rate to damp the motion.
				error.i -= lean_rate.i * 0.5f;
				error.j -= lean_rate.j * 0.5f;
				vector2f agreement;
				agreement.i = (real)(fabs(error.i) * SIGN(error.i * throttle.i));
				agreement.j = (real)(fabs(error.j) * SIGN(error.j * throttle.j));
				tilt.i += vehicle_pin(agreement.i + 1.0f, k_skating_minimum_tilt_scale, k_skating_maximum_tilt_scale)
					* throttle.i * k_skating_tilt_input_scale;
				tilt.j += vehicle_pin(agreement.j + 1.0f, k_skating_minimum_tilt_scale, k_skating_maximum_tilt_scale)
					* throttle.j * k_skating_tilt_input_scale;
				tilt.i += error.i * ((1.0f - vehicle->up.k) * k_skating_level_scale);
				tilt.j += error.j * ((1.0f - vehicle->up.k) * k_skating_level_scale);
			}
			else
			{
				tilt.i += throttle.i * k_skating_tilt_input_scale;
				tilt.j += throttle.j * k_skating_tilt_input_scale;
			}
			vector3f turning = *g_real_math_zero_vector3d;
			vector3f_add_scaled(&turning, &left, VEHICLE_BODY(state)->inertia.tensor.left.j * tilt.i, &turning);
			/* a variable of its own to match the original's code */
			real roll_torque = 0.0f - VEHICLE_BODY(state)->inertia.tensor.forward.i * tilt.j;
			vector3f_add_scaled(&turning, &vehicle->forward, roll_torque, &turning);
			vector3f_add_scaled(&torque, &turning, 1.0f - vehicle->skating.motion.traction.fraction, &torque);
		}
		if (TEST_FIELD_BIT(VEHICLE_DRIVING_FLAGS(vehicle->skating.status.flags)->is_braking))
		{
			/* With forward speed and grip, braking lifts the vehicle and raises its nose. */
			real fraction = vehicle_dot(&vehicle->forward, &linear_velocity) / definition->speed.maximum;
			fraction = PIN(fraction, 0.0f, 1.0f);
			vector3f left;
			cross3f_staged(&vehicle->up, &vehicle->forward, &left);
			if (fraction > 0.0f)
			{
				vector3f_add_scaled(&torque, &left, VEHICLE_BODY(state)->inertia.tensor.left.j * fraction *
					vehicle->skating.motion.traction.fraction * -k_skating_brake_pitch_scale, &torque);
				vector3f_add_scaled(&force, g_real_math_up3d, VEHICLE_BODY(state)->inertia.mass * fraction *
					vehicle->skating.motion.traction.fraction * k_skating_brake_lift, &force);
			}
			if (vehicle->skating.status.airborne_ticks > 0)
			{
				vector3f direction;
				cross3f(&left, g_real_math_up3d, &direction);
				if (vector3f_normalize_get_length(&direction) > 0.0f)
				{
					/* The forward and upward push grows as grip falls and fades over one second in the air. */
					real fade = 1.0f - vehicle->skating.status.airborne_ticks * dt;
					real strength = (1.0f - vehicle->skating.motion.traction.fraction) * VEHICLE_BODY(state)->inertia.mass * PIN(fade, 0.0f, 1.0f);
					/* a variable of its own to match the original's code */
					real push = strength * k_skating_air_brake_push;
					vector3f_add_scaled(&force, &direction, push, &force);
					vector3f_add_scaled(&force, g_real_math_up3d, strength * k_skating_air_brake_lift, &force);
				}
			}
		}
		vector3f_scale(&force, driver_power_scale, &force);
		vector3f_scale(&torque, driver_power_scale, &torque);
	}

	// Damage to a hover marker's region can make its lift fluctuate.
	long region_count;
	s_damage_region_choice *regions;
	long i;
	// The region query writes the array address through a long pointer.
	object_get_region_arrays(vehicle_index, &region_count, NULL, NULL, (long *)&regions);
	for (i = 0; i < definition->physics.hover_point_count; i++)
	{
		s_hover_point_definition const *point = &definition->physics.hover_points[i];
		state->points[i].driver_power_scale = driver_power_scale;
		if (field_bit_test(point->flags, _hover_wobble_by_damage_bit) && point->region_index >= 0 && point->region_index < region_count)
			state->points[i].wobble = point->wobble_by_damage_state[regions[point->region_index].damage_state];
		else
			state->points[i].wobble = 0.0f;
	}
	state->steering = heading_error;
	vehicle_apply_physics_step(vehicle_index, state, 0.0f, &force, &torque);

	/* Grip follows the fraction of points touching, reduced by tilt, by at most 0.1 per tick. */
	real upright = MAX(k_skating_minimum_grip_scale, vehicle->up.k);
	real touching = 0.0f;
	long touching_count = 0;
	for (i = 0; i < definition->physics.hover_point_count; i++)
	{
		if (state->points[i].touching)
			touching_count++;
	}
	/* after the loop, i is the number of points; read this way to match the original's code */
	if (i > 0)
		touching = (real)touching_count / (real)i;
	touching *= upright;
	real goal = PIN(touching, 0.0f, 1.0f);
	real change = goal - vehicle->skating.motion.traction.fraction;
	if (change > k_skating_grip_step)
		vehicle->skating.motion.traction.fraction += k_skating_grip_step;
	else if (-k_skating_grip_step > change)
		vehicle->skating.motion.traction.fraction -= k_skating_grip_step;
	else
		vehicle->skating.motion.traction.fraction = goal;
}

// Returns how long the chosen roll or loop lasts, in seconds, or zero without a trick.
// The trick number stays set after its duration expires.
PRIVATE inline real vehicle_trick_duration(long vehicle_index)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);

	if (vehicle->trick > _vehicle_no_trick)
	{
		if (vehicle->trick > _vehicle_roll_right)
		{
			if (vehicle->trick == _vehicle_loop)
			{
				return g_vehicle_loop_trick_duration;
			}
		}
		else
		{
			return g_vehicle_roll_trick_duration;
		}
	}
	return 0.0f;
}

/* Returns trick progress from 0 toward 1, or 0 without an active trick. At the end of its duration
   the progress drops back to 0 without reaching 1. Rolls slow down and loops speed up. */
// @retail 0xf4250
real vehicle_get_trick_progress(long vehicle_index)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	real elapsed = vehicle->trick_ticks * g_game_time_globals->seconds_per_tick;
	real duration = vehicle_trick_duration(vehicle_index);
	real result = 0.0f;

	if (duration > elapsed)
	{
		if (vehicle->trick == _vehicle_roll_left || vehicle->trick == _vehicle_roll_right)
		{
			real remaining = 1.0f - elapsed / duration;

			result = 1.0f - remaining * remaining;
		}
		else
		{
			result = elapsed / duration;
			result *= result;
		}
	}
	return result;
}

// Returns whether a trick is still running: one is chosen and its time is not up.
// @retail 0xf42f0
bool vehicle_is_performing_trick(long vehicle_index)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	bool result = false;

	if (vehicle->trick)
	{
		real elapsed = vehicle->trick_ticks * g_game_time_globals->seconds_per_tick;

		result = vehicle_trick_duration(vehicle_index) > elapsed;
	}
	return result;
}

// Returns the trick the driver requests or _vehicle_no_trick. The driver must brake without
// pressing boost and push the stick past 0.75 forward or backward or past 0.7 sideways.
// Within 36 degrees of backward the stick requests a loop, less than 5 degrees from forward no trick,
// and elsewhere a roll to that side.
// @retail 0xf4360
long vehicle_get_requested_trick(long vehicle_index)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	long result = _vehicle_no_trick;

	if (TEST_FIELD_BIT(VEHICLE_DRIVING_FLAGS(vehicle->driving_flags)->is_braking) && !(vehicle->input_buttons & k_unit_boost_button))
	{
		real throttle = vehicle->throttle >= 0.0f ? vehicle->throttle : 0.0f - vehicle->throttle;
		real steering = vehicle->steering >= 0.0f ? vehicle->steering : 0.0f - vehicle->steering;

		if (throttle > k_trick_throttle_threshold || steering > k_trick_steering_threshold)
		{
			real angle = (real)atan2(vehicle->steering, vehicle->throttle);
			real direction = fmod(angle + k_two_full_turns, k_unit_full_turn);

			if (PIN(direction, k_loop_angle_min, k_loop_angle_max) == direction)
			{
				result = _vehicle_loop;
			}
			else if (!(k_roll_left_angle_min > direction) && !(direction > k_roll_right_angle_max))
			{
				if (PIN(direction, 0.0f, k_loop_angle_min) == direction)
				{
					result = _vehicle_roll_left;
				}
				else
				{
					result = _vehicle_roll_right;
				}
			}
		}
	}
	return result;
}

/* Rotates vector toward side for positive angles. Both must be perpendicular unit vectors. */
PRIVATE inline void vehicle_turn_toward(vector3f const *side, real sine, vector3f *vector, real cosine)
{
	vector->i = cosine * vector->i + sine * side->i;
	vector->j = cosine * vector->j + sine * side->j;
	vector->k = cosine * vector->k + sine * side->k;
}

/* Turns a vector about a unit axis at a right angle to it, by the sine and cosine of an angle. */
PRIVATE inline void vehicle_turn_about(vector3f const *axis, real sine, real cosine, vector3f *vector)
{
	vector3f cross;

	cross3f(axis, vector, &cross);
	vector->i = cosine * vector->i + sine * cross.i;
	vector->j = cosine * vector->j + sine * cross.j;
	vector->k = cosine * vector->k + sine * cross.k;
}

/* Builds the driver's unbanked heading in facing and returns true if it applies a roll or loop to result.
   Positive trick progress turns that heading through part of the roll or loop.
   Otherwise, including the first tick of a trick, it copies the current physics orientation to result
   and returns false. */
// @retail 0xf44a0
bool __stdcall vehicle_build_trick_orientation(long vehicle_index, matrix3x3 *facing, s_vehicle_physics_state *state,
	matrix3x3 *result)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	real fraction = vehicle_get_trick_progress(vehicle_index);
	bool has_trick_orientation = fraction > 0.0f;

	// The projection removes any bank from the driver's starting orientation.
	facing->forward = vehicle->facing_goal;
	facing->up = *g_real_math_up3d;

	vector3f projection;

	vector3f_scale(&facing->forward, vehicle_dot(&facing->up, &facing->forward), &projection);
	vector3d_from_points3d(&projection.xyz, &facing->up.xyz, &facing->up);
	if (vector3f_normalize_get_length(&facing->up) == 0.0f)
	{
		facing->up = *g_real_math_forward3d;
	}
	cross3f_staged(&facing->up, &facing->forward, &facing->left);
	if (has_trick_orientation)
	{
		// A right roll's angle is progress times 348.75 degrees minus 11.25 degrees. A left roll uses the negative
		// of that angle. Both end about 22.5 degrees short of a full turn.
		real const lead_angle = k_roll_lead_angle;
		real const sweep_angle = k_roll_sweep_angle;
		real const full_turn = k_unit_full_turn;
		long double angle;
		real cosine;
		real sine;
		vector3f backward;

		*result = *facing;
		switch (vehicle->trick)
		{
		case _vehicle_roll_left:
			angle = (real)(lead_angle - fraction * sweep_angle);
			break;
		case _vehicle_roll_right:
			angle = fraction * sweep_angle - lead_angle;
			break;
		default:
			angle = fraction * full_turn;
			sine = (real)sin(angle);
			cosine = (real)cos(angle);
			backward.i = 0.0f - result->forward.i;
			backward.j = 0.0f - result->forward.j;
			backward.k = 0.0f - result->forward.k;
			result->forward.i = cosine * result->forward.i + sine * result->up.i;
			result->forward.j = cosine * result->forward.j + sine * result->up.j;
			result->forward.k = cosine * result->forward.k + sine * result->up.k;
			vehicle_turn_toward(&backward, sine, &result->up, cosine);
			goto build_left;
		}
		vehicle_turn_about(&result->forward, (real)sin(angle), (real)cos(angle), &result->up);
build_left:
		cross3f_staged(&result->up, &result->forward, &result->left);
	}
	else
	{
		*result = state->matrix.rotation;
	}
	return has_trick_orientation;
}

void __stdcall vehicle_emit_engine_wash(long vehicle_index);
void __stdcall vehicle_emit_ground_spray(long vehicle_index);

// Counts consecutive braking ticks for wheel drive, up to 254. Other drives reset the count.
// The button always counts. Throttle opposing forward or backward motion counts above
// one unit per second of total speed.
// @retail 0xf5bf0
void vehicle_update_brake_timer(long vehicle_index)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	s_vehicle_tag_definition *definition = VEHICLE_DEFINITION_GET(vehicle);
	long count;

	if (definition->type == _vehicle_wheel_drive)
	{
		if (vehicle->input_buttons & k_vehicle_brake_button)
		{
			goto braking;
		}
		if (vehicle->throttle != 0.0f)
		{
			vector3f velocity;

			object_root_read_velocities(vehicle_index, &velocity, NULL);
			if (vector3f_normalize_get_length(&velocity) > 1.0f)
			{
				if (0.0f > vehicle->throttle)
				{
					if (dot3f(&velocity, &vehicle->forward) > 0.0f)
					{
						goto braking;
					}
				}
				else if (vehicle->throttle > 0.0f && 0.0f > dot3f(&velocity, &vehicle->forward))
				{
					goto braking;
				}
			}
		}
	}
	count = 0;
	goto done;

braking:
	count = MIN(vehicle->brake_ticks + 1, (long)k_vehicle_counter_before_none);
done:
	vehicle->brake_ticks = (byte)count;
}

/* Sets or clears an actor's seat reservation and returns true if the seat index is 0 through 31.
   Other indices return false and leave the reservations unchanged. */
// @retail 0xf5d10
bool __stdcall vehicle_set_seat_reservation(long vehicle_index, long seat_index, bool reserved)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	bool result = false;

	if (seat_index >= 0 && seat_index < k_seat_reservation_bits)
	{
		if (reserved)
		{
			vehicle->actor_reserved_seats |= 1 << seat_index;
		}
		else
		{
			vehicle->actor_reserved_seats &= ~(1 << seat_index);
		}
		result = true;
	}
	return result;
}

/* Returns true if the wheel brakes are on. Opposing the motion with the throttle can engage
   them for less than half a second. Once the brake timer starts, holding the brake button keeps
   them engaged beyond that. The wheel drive resets the timer when it finds both inputs released. */
// @retail 0xf5d70
bool vehicle_is_braking(long vehicle_index)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);

	return vehicle->brake_ticks && (k_brake_hold_seconds > vehicle->brake_ticks *
		g_game_time_globals->seconds_per_tick || (vehicle->input_buttons & k_vehicle_brake_button));
}

/* Returns the requested parking brake strength from 0 to 1. It rises after 0.45 seconds of idle
   time and reaches 1 another 0.8 seconds later, unless the tick rate is so high that the
   idle timer stops at 126 ticks before that.
   With a driver at 1.75 units per second or more, it returns zero.
   The physics step applies the requested brake only if the ground contacts can hold it. */
// @retail 0xf5e00
real vehicle_get_parking_brake_strength(long vehicle_index)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	long delay = real_to_long(g_game_time_globals->ticks_per_second * k_parking_delay_seconds);
	real result = 0.0f;

	if ((char)vehicle->idle_ticks > delay &&
		(vehicle->driver_index == NONE || k_parking_speed_squared > vehicle->linear_velocity.i * vehicle->linear_velocity.i +
			vehicle->linear_velocity.j * vehicle->linear_velocity.j +
			vehicle->linear_velocity.k * vehicle->linear_velocity.k))
	{
		real brake = ((char)vehicle->idle_ticks * g_game_time_globals->seconds_per_tick - k_parking_delay_seconds) * k_parking_brake_rate;

		result = PIN(brake, 0.0f, 1.0f);
	}
	return result;
}

/* Counts the ticks for which the vehicle stands idle, up to 126. The parking brake waits for them.
   An idle vehicle has no driver or moves at no more than 1.75 units per second. One of its contacts has to grip the
   ground, and it has to brake or get no input. No input means at most 0.001 of throttle on wheel drive and of all
   three inputs together on the others. Any other tick sets the count to zero.
   With 16 contacts the signed mask cannot equal 65535, so the contact test always passes. */
// @retail 0xf5ee0
void vehicle_update_idle_timer(long vehicle_index)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	s_vehicle_tag_definition *definition = VEHICLE_DEFINITION_GET(vehicle);
	bool pushed;

	if (definition->type == _vehicle_wheel_drive)
	{
		pushed = (vehicle->throttle >= 0.0f ? vehicle->throttle : 0.0f - vehicle->throttle) > k_vehicle_idle_input_threshold;
	}
	else
	{
		vector3f const *input = &vehicle->movement_input;

		pushed = input->i * input->i + input->j * input->j + input->k * input->k
			> k_vehicle_idle_input_threshold * k_vehicle_idle_input_threshold;
	}
	// With all 16 contact bits set, the signed short promotes to -1 and differs from 65535, as in the original.
	if ((!pushed || vehicle_is_braking(vehicle_index)) &&
		vehicle->contact_flags != (1 << definition->physics.contact_count) - 1 &&
		(vehicle->driver_index == NONE || !(vehicle->linear_velocity.i * vehicle->linear_velocity.i +
			vehicle->linear_velocity.j * vehicle->linear_velocity.j +
			vehicle->linear_velocity.k * vehicle->linear_velocity.k > k_parking_speed_squared)))
	{
		vehicle->idle_ticks = (byte)MIN((char)vehicle->idle_ticks + 1, (long)k_vehicle_idle_ticks_max);
	}
	else
	{
		vehicle->idle_ticks = 0;
	}
}

// Starts engine wash for hover vehicles and ground spray for skating vehicles.
// @retail 0xf6010
void vehicle_update_ground_effects(long vehicle_index)
{
	switch (VEHICLE_DEFINITION_GET(VEHICLE_GET(vehicle_index))->type)
	{
	case _vehicle_kind_hover:
		vehicle_emit_engine_wash(vehicle_index);
		break;
	case _vehicle_skating:
		vehicle_emit_ground_spray(vehicle_index);
		break;
	}
}

/* Starts engine wash effects where rays from the vehicle's wash markers hit a surface.
   Lift speed sets the ray length for primary markers. Secondary markers use the stored turn rate
   fraction. It starts at zero and only flight updates it from angular speed.
   Negative lengths reverse the rays. Both effect scales fade to zero at the ray's end. */
// @retail 0xf6060
void __stdcall vehicle_emit_engine_wash(long vehicle_index)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	s_vehicle_tag_definition *definition = VEHICLE_DEFINITION_GET(vehicle);

	if (definition->engine_wash_effect_index != NONE)
	{
		s_object_marker markers[k_wash_marker_capacity];
		short primary_count = object_find_markers(vehicle_index, _marker_wash_primary, markers, (long)NUMBEROF(markers) - 1, false);
		long count = primary_count;
		short secondary_count = object_find_markers(vehicle_index, _marker_wash_secondary, &markers[count],
			(long)NUMBEROF(markers) - primary_count, false);
		short i = 0;

		/* the count is never negative; said here to match the original's code */
		__assume(secondary_count >= 0);
		count += secondary_count;
		// Each marker probes for a surface within reach of the wash.
		for (; i < count; i++)
		{
			s_object_marker *marker = &markers[i];
			s_collision_test_result collision;
			vector3f direction;
			vector3f vector;
			real length;

			collision.material_type = NONE;
			random_vector_in_cone(&g_random_seeds->local_seed, &marker->matrix.forward, 0.0f, k_engine_wash_cone_radians, &direction);
			length = (i < primary_count ? vehicle->lift_speed : vehicle->turn_rate_fraction)
				* k_wash_ray_length_scale + k_wash_ray_base_length;
			vector.i = direction.i * length;
			vector.j = direction.j * length;
			vector.k = direction.k * length;
			if (collision_trace_line((k_collision_level_geometry_mask | k_collision_fog_planes_flag), &marker->matrix.position,
				&vector, vehicle_index, NONE,
				&collision))
			{
				s_effect_marker effect_markers[k_impact_marker_count];
				s_effect_parameters parameters;
				vector3f facing = direction;
				real scale;

				// Reversing the ray leaves the impact direction unchanged.
				vector3f_normalize_or_default(&facing, g_real_math_down3d);
				effect_markers_from_impact(&collision.point, &facing, effect_markers, &collision.plane.n);
				scale = 1.0f - collision.t;
				memset(&parameters, 0, sizeof(parameters));
				parameters.scale_a_function = 0;
				parameters.scale_b_function = 0;
				parameters.tint_color_index = 0;
				parameters.marker_name = _string_id_none;
				parameters.light_color = k_default_effect_color;
				parameters.surface_color = k_default_effect_color;
				parameters.source = NULL;
				parameters.node_index = NONE;
				parameters.object_index = NONE;
				parameters.owner.object_index = NONE;
				parameters.owner.player_index = NONE;
				parameters.owner.team = NONE;
				parameters.tag_index = definition->engine_wash_effect_index;
				parameters.marker_count = (long)NUMBEROF(effect_markers);
				parameters.markers = effect_markers;
				// Engine wash bypasses the usual effect distance test.
				parameters.flags = k_force_effect_creation;
				parameters.scale_a = scale;
				parameters.scale_b = scale;
				effect_new_from_parameters(&parameters);
			}
		}
	}
}

/* Starts spray effects where rays from a skating vehicle's primary wash markers hit a surface. The rays are one unit
   long and run only while driver power is positive. Spray strength grows with driver power, proximity and downward
   marker tilt. The seventh effect marker points along the reflected ray halfway to the hit. The cone angle is 15
   radians here, which scatters the rays in all directions, and 15 degrees for engine wash. */
// @retail 0xf62f0
void __stdcall vehicle_emit_ground_spray(long vehicle_index)
{
	if (TEST_FIELD_BIT(g_vehicle_ground_spray_enabled))
	{
		s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
		s_vehicle_tag_definition *definition = VEHICLE_DEFINITION_GET(vehicle);

		if (definition->engine_wash_effect_index != NONE)
		{
			if (vehicle->driver_power > 0.0f)
			{
				// Use only the primary wash markers for spray.
				s_object_marker markers[k_wash_marker_capacity];
				short count = object_find_markers(vehicle_index, _marker_wash_primary, markers, (long)NUMBEROF(markers) - 1, false);

				for (short marker_index = 0; marker_index < count; ++marker_index)
				{
					s_object_marker *marker = &markers[marker_index];
					vector3f direction;
					s_collision_test_result collision;
					vector3f vector;

					collision.material_type = NONE;
					random_vector_in_cone(&g_random_seeds->local_seed, &marker->matrix.forward, 0.0f, k_spray_cone_radians, &direction);
					vector3f_assign(&vector, direction.i, direction.j, direction.k);
					if (collision_trace_line((k_collision_level_geometry_mask | k_collision_fog_planes_flag),
						&marker->matrix.position, &vector, vehicle_index, NONE,
						&collision))
					{
						// Only a downward-facing marker close enough to hit geometry or a fog plane produces spray.
						real strength = PIN((1.0f - collision.t) * (0.0f - marker->matrix.forward.k) * vehicle->driver_power,
							0.0f, 1.0f);

						if (strength > 0.0f)
						{
							s_effect_marker effect_markers[k_impact_marker_count + 1];
							s_effect_parameters parameters;
							point3f middle;
							real twice_normal_component;

							// Add the reflected ray at the midpoint to the ordinary impact markers.
							middle.x = (marker->matrix.position.x + collision.point.x) * 0.5f;
							middle.y = (marker->matrix.position.y + collision.point.y) * 0.5f;
							middle.z = (marker->matrix.position.z + collision.point.z) * 0.5f;
							vector3f facing = direction;
							vector3f_normalize_or_default(&facing, g_real_math_down3d);
							effect_markers_from_impact(&collision.point, &facing, effect_markers, &collision.plane.n);
							twice_normal_component = (collision.plane.n.i * facing.i + facing.j * collision.plane.n.j +
								facing.k * collision.plane.n.k) * 2.0f;
							effect_markers[k_impact_marker_count].position = middle;
							memset(&parameters, 0, sizeof(parameters));
							parameters.scale_a_function = 0;
							parameters.scale_b_function = 0;
							parameters.tint_color_index = 0;
							parameters.marker_name = _string_id_none;
							effect_markers[k_impact_marker_count].name = _marker_spray_reflection;
							effect_markers[k_impact_marker_count].forward.i = facing.i - collision.plane.n.i * twice_normal_component;
							effect_markers[k_impact_marker_count].forward.j = facing.j - collision.plane.n.j * twice_normal_component;
							effect_markers[k_impact_marker_count].forward.k = facing.k - collision.plane.n.k * (real)twice_normal_component;
							parameters.light_color = k_default_effect_color;
							parameters.source = NULL;
							parameters.surface_color = k_default_effect_color;
							parameters.node_index = NONE;
							parameters.object_index = NONE;
							parameters.owner.object_index = NONE;
							parameters.owner.player_index = NONE;
							parameters.owner.team = NONE;
							parameters.tag_index = definition->engine_wash_effect_index;
							parameters.marker_count = (long)NUMBEROF(effect_markers);
							parameters.markers = effect_markers;
							parameters.flags = k_force_effect_creation;
							parameters.scale_a = strength;
							parameters.scale_b = strength;
							effect_new_from_parameters(&parameters);
						}
					}
				}

			}
		}
	}
}

/* Measures suspension compression and returns true if it requests the suspension sound.
   Changed compression requests a late update for the active root object.
   Rays point down the vehicle's axis from node zero. Other nodes give a target of zero.
   Missing or unnamed markers leave compression unchanged.
   With stagger_and_smooth set, each ray runs every fourth tick. Compression moves halfway
   to the latest sample each tick, rounded down to a byte. Clear the flag for a final
   update at rest to sample all rays at once and take the full sample without sound. */
// @retail 0xf6670
bool __stdcall vehicle_update_suspension(long vehicle_index, bool stagger_and_smooth)
{
	bool sounded = false;
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	s_vehicle_tag_definition *definition = VEHICLE_DEFINITION_GET(vehicle);
	s_animation_state *state = vehicle_animation_state_get(vehicle);

	if (!(definition->physics.flags_low & k_vehicle_disable_physics_step))
	{
		long region_count;
		long region_records_address;
		s_graph_suspension_iterator iterator;
		real largest_rise = 0.0f;

		object_get_region_arrays(vehicle_index, &region_count, NULL, NULL, &region_records_address);
		bool changed = false;

		while (animation_graph_next_suspension(&iterator, graph_tag_get(state->graph_tag_index)))
		{
			long index = iterator.index;
			byte packed_compression = ((byte *)vehicle->suspension_compression)[index];
			real current_compression = packed_compression == k_suspension_full ? 1.0f : packed_compression * (1.0f / k_suspension_byte_max);
			s_object_marker marker;

			if (object_find_markers(vehicle_index, iterator.marker_name, &marker, 1, false) == 1 && iterator.marker_name)
			{
				real offset;
				real extension_depth;
				real compression_depth;
				real compression_fraction;
				long contact_count = definition->physics.contact_count;
				s_friction_point_definition const *contact = NULL;
				long i;

				// Use the first friction point with the same damage region name and a region index other than NONE.
				for (i = 0; i < contact_count; i++)
				{
					s_friction_point_definition const *entry = &definition->physics.friction_points[i];

					if (entry->damage_region_name == iterator.damage_region_name && entry->region_index != NONE)
					{
						contact = entry;
						break;
					}
				}

				/* Use the damaged wheel depths once the region reaches the contact's damage threshold. */
				if (contact && ((s_damage_region_choice const *)region_records_address)[contact->region_index].damage_state >=
					contact->damage_state_threshold)
				{
					offset = iterator.damaged_ray_offset;
					compression_depth = iterator.damaged_compression_depth;
					extension_depth = iterator.damaged_extension_depth;
				}
				else
				{
					offset = iterator.ray_offset;
					compression_depth = iterator.compression_depth;
					extension_depth = iterator.extension_depth;
				}

				// The offset shifts the start of the ray along the up axis. The vector helper treats
				// the point as three components and writes the result back in place.
				s_vehicle_ray ray;

				ray.point = marker.matrix.position;
				ray.vector = vehicle->up;
				vector3f_add_scaled((vector3f const *)&ray.point, &ray.vector, offset,
					(vector3f *)&ray.point);
				real reach = 0.0f - extension_depth;

				ray.vector.i = ray.vector.i * reach;
				ray.vector.j = ray.vector.j * reach;
				ray.vector.k = ray.vector.k * reach;
				if (!marker.node_index)
				{
					// Stagger the rays by suspension animation and reuse the last sample between casts.
					if (stagger_and_smooth && (g_game_time_globals->game_time + index) % (long)k_suspension_sample_period)
					{
						byte last_sample = ((byte *)vehicle->suspension_samples)[index];

						compression_fraction = last_sample == k_suspension_full ? 1.0f : last_sample * (1.0f / k_suspension_byte_max);
					}
					else
					{
						c_physlib_bounds_volume_ray_query *query_volume = NULL;
						s_physlib_component *component;

						if (vehicle->physlib_component_index != NONE)
						{
							component = physlib_component_get(vehicle->physlib_component_index);

							if (TEST_FIELD_BIT(component->is_in_world))
							{
								// The component stores the address of its query volume as a long.
								query_volume = (c_physlib_bounds_volume_ray_query *)component->query_bounds_volume_address;
							}
						}

						// Estimate distance from the clamped ray's hit fraction and the original extension depth.
						// Compression falls from full at compression_depth to zero at extension_depth.
						// Without a hit, only a start in solid space or outside the level gives full compression.
						if (query_volume && query_volume->physlib_bounded_ray_find_nearest(&ray, NONE))
						{
							real extension_past_compression = ray.t * extension_depth - compression_depth;
							real travel = extension_depth - compression_depth;

							compression_fraction = 1.0f - extension_past_compression / travel;

							if (compression_fraction < 0.0f)
							{
								compression_fraction = 0.0f;
							}
							else if (compression_fraction > 1.0f)
							{
								compression_fraction = 1.0f;
							}
						}
						else
						{
							compression_fraction = collision_point_is_inside_solid(k_collision_suspension_mask, &ray, vehicle_index, NONE) ? 1.0f : 0.0f;
						}
						((byte *)vehicle->suspension_samples)[index] = real_pack_byte_rounded_down(0.0f, 1.0f, compression_fraction);
					}
				}
				else
				{
					compression_fraction = 0.0f;
				}

				// Measure the rise before smoothing the pose.
				if (compression_fraction - current_compression > largest_rise)
				{
					largest_rise = compression_fraction - current_compression;
				}
				long quantized = real_pack_byte_rounded_down(0.0f, 1.0f,
					stagger_and_smooth ? (compression_fraction + current_compression) * 0.5f : compression_fraction);

				if (((byte *)vehicle->suspension_compression)[index] != quantized)
				{
					changed = true;
					((byte *)vehicle->suspension_compression)[index] = quantized;
				}
			}
		}
		/* Only the staggered mode can trigger a sound. The rise is measured before smoothing. */
		if (definition->suspension_sound_index != NONE && largest_rise > k_suspension_sound_threshold && stagger_and_smooth)
		{
			sound_play_on_node(vehicle_index, NONE, g_real_math_origin3d, g_real_math_forward3d,
				PIN((largest_rise - k_suspension_sound_threshold) * k_suspension_sound_scale, 0.0f, 1.0f), definition->suspension_sound_index);
			sounded = true;
		}
		if (changed)
		{
			object_request_late_update(vehicle_index);
		}
	}
	word_flags_set(&vehicle->driving_flags, _vehicle_update_suspension_bit, stagger_and_smooth);
	return sounded;
}

/* Returns value divided by maximum, or zero if the absolute value of maximum is at most 0.001. */
// @retail 0xf78b0
static inline real __stdcall vehicle_get_limit_fraction(real value, real maximum)
{
	real result = 0.0f;

	if ((real)fabs(maximum) > k_vehicle_limit_epsilon)
	{
		result = value / maximum;
	}
	return result;
}

// Reads one real of the vehicle tag by its offset. Read as members of s_vehicle_tag_definition, or with brackets round
// the whole macro, the limits make other code than the original's in vehicle_query_function_value.
#define VEHICLE_LIMIT_FIELD(definition, member) \
	*(real *)((definition) + offsetof(s_vehicle_tag_definition, member))

/* Returns the magnitude of a speed or steering limit, which can be zero.
   limit is one of the _limit_ values at the head of the file. Steering limits are in radians. */
// @retail 0xf78e0
static inline real __stdcall vehicle_get_control_limit(long vehicle_index, long limit)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	byte *definition = g_tag_instances[vehicle->definition_index & k_tag_index_mask].bytes;
	real result;

	switch (limit)
	{
	case _limit_forward:
		result = (real)fabs(VEHICLE_LIMIT_FIELD(definition, speed.maximum));
		break;
	case _limit_reverse:
		result = (real)fabs(VEHICLE_LIMIT_FIELD(definition, speed.negative_limit));
		break;
	case _limit_speed:
		result = MAX((real)fabs(VEHICLE_LIMIT_FIELD(definition, speed.maximum)),
			(real)fabs(VEHICLE_LIMIT_FIELD(definition, speed.negative_limit)));
		break;
	case _limit_left_slide:
		result = (real)fabs(VEHICLE_LIMIT_FIELD(definition, slide.maximum));
		break;
	case _limit_right_slide:
		result = (real)fabs(VEHICLE_LIMIT_FIELD(definition, slide.negative_limit));
		break;
	case _limit_slide:
		result = MAX((real)fabs(VEHICLE_LIMIT_FIELD(definition, slide.maximum)),
			(real)fabs(VEHICLE_LIMIT_FIELD(definition, slide.negative_limit)));
		break;
	case _limit_left_steering:
		result = (real)fabs(VEHICLE_LIMIT_FIELD(definition, steering_angles.lo) * k_radians_per_degree);
		break;
	case _limit_right_steering:
		result = (real)fabs(VEHICLE_LIMIT_FIELD(definition, steering_angles.hi) * k_radians_per_degree);
		break;
	case _limit_steering:
		result = MAX((real)fabs(VEHICLE_LIMIT_FIELD(definition, steering_angles.lo) * k_radians_per_degree),
			(real)fabs(VEHICLE_LIMIT_FIELD(definition, steering_angles.hi) * k_radians_per_degree));
		break;
	default:
		__assume(0);
	}
	return result;
}

inline bool __stdcall word_flag_is_set(long bit, word const *flags);

// Returns true for a known model input and writes its value (0 to 1) and active flag.
// An unknown name returns false and leaves both outputs unchanged. Positive values are active.
// At zero, engine stays active. powered_engine stays active only with positive driver power.
// @retail 0xf6d10
bool __stdcall vehicle_query_function_value(long vehicle_index, long name, real *value, bool *active)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	s_vehicle_tag_definition *definition = VEHICLE_DEFINITION_GET(vehicle);
	bool forced = false;
	real result = 0.0f;

	switch (name)
	{
	// Divide turn magnitude by the named side's limit. Requested forward and reverse speeds use the sign.
	case _animation_turn_left:
		result = vehicle_get_limit_fraction((real)fabs(vehicle->steering_angle),
			vehicle_get_control_limit(vehicle_index, _limit_left_steering));
		break;
	case _animation_turn_right:
		result = vehicle_get_limit_fraction((real)fabs(vehicle->steering_angle),
			vehicle_get_control_limit(vehicle_index, _limit_right_steering));
		break;
	case _vehicle_function_turn_magnitude_by_left_limit:
		result = vehicle_get_limit_fraction((real)fabs(vehicle->turn), vehicle_get_control_limit(vehicle_index, _limit_left_slide));
		break;
	case _vehicle_function_turn_magnitude_by_right_limit:
		result = vehicle_get_limit_fraction((real)fabs(vehicle->turn), vehicle_get_control_limit(vehicle_index, _limit_right_slide));
		break;
	case _vehicle_function_turn_and_engine:
		if (vehicle->gear == (char)k_no_pending_gear || vehicle->gear == NONE)
		{
			break;
		}
		result = vehicle_get_limit_fraction((real)fabs(vehicle->turn),
			vehicle_get_control_limit(vehicle_index, _limit_slide));
		result = (result + vehicle_get_limit_fraction(vehicle->engine_angular_velocity, definition->maximum_angular_velocity)) * 0.5f;
		break;
	case _vehicle_function_requested_speed:
		result = vehicle_get_limit_fraction((real)fabs(vehicle->speed),
			vehicle_get_control_limit(vehicle_index, _limit_speed));
		break;
	case _vehicle_function_requested_forward:
	{
		/* a variable of its own to match the original's code */
		real forward = 0.0f > vehicle->speed ? 0.0f : vehicle->speed;

		result = vehicle_get_limit_fraction(forward, vehicle_get_control_limit(vehicle_index, _limit_forward));
		break;
	}
	case _vehicle_function_requested_reverse:
		result = vehicle_get_limit_fraction((real)fabs(vehicle->speed > 0.0f ? 0.0f : vehicle->speed),
			vehicle_get_control_limit(vehicle_index, _limit_reverse));
		break;
	case _vehicle_function_requested_slide:
		result = vehicle_get_limit_fraction((real)fabs(vehicle->turn),
			vehicle_get_control_limit(vehicle_index, _limit_slide));
		break;
	case _vehicle_function_drive_or_slide:
	{
		real driven = vehicle_get_limit_fraction((real)fabs(vehicle->speed),
			vehicle_get_control_limit(vehicle_index, _limit_speed));
		real turning = vehicle_get_limit_fraction((real)fabs(vehicle->turn),
			vehicle_get_control_limit(vehicle_index, _limit_slide));

		result = driven > turning ? driven : turning;
		break;
	}
	case _vehicle_function_steering:
		result = vehicle_get_limit_fraction((real)fabs(vehicle->steering_angle),
			vehicle_get_control_limit(vehicle_index, _limit_steering));
		break;
	case _vehicle_function_brakes:
		result = (vehicle_is_braking(vehicle_index) || (vehicle->input_buttons & k_vehicle_brake_button) ||
			TEST_FIELD_BIT(VEHICLE_DRIVING_FLAGS(vehicle->driving_flags)->is_handbrake_engaged)) ? 1.0f : 0.0f;
		break;
	case _unit_function_boost:
		if (vehicle->input_buttons & k_vehicle_turn_boost_button)
		{
			result = 1.0f;
		}
		else
		{
			result = unit_get_boost_fraction(vehicle_index);
		}
		break;

	// Report actual motion separately from the requested speeds.
	case _vehicle_function_speed:
		result = vehicle_get_limit_fraction(magnitude3d(&vehicle->linear_velocity),
			vehicle_get_control_limit(vehicle_index, _limit_speed));
		break;
	case _vehicle_function_water_speed:
	{
		// The speed counts if the underwater flag or bit 2 is set. The meaning of bit 2 is unknown.
		bool speed_enabled = (vehicle->object_flags & k_water_speed_object_flags) != 0;

		if (speed_enabled)
		{
			result = vehicle_get_limit_fraction(magnitude3d(&vehicle->linear_velocity),
			vehicle_get_control_limit(vehicle_index, _limit_speed));
		}
		else
		{
			result = 0.0f;
		}
		break;
	}
	case _vehicle_function_contact_speed:
		if (vehicle->contact_ticks > 0)
		{
			result = vehicle_get_limit_fraction(magnitude3d(&vehicle->linear_velocity),
				vehicle_get_control_limit(vehicle_index, _limit_speed));
		}
		else
		{
			result = 0.0f;
		}
		break;
	case _vehicle_function_forward_speed:
		result = vehicle_get_limit_fraction((real)fabs(dot3f(&vehicle->forward, &vehicle->linear_velocity)),
			vehicle_get_control_limit(vehicle_index, _limit_speed));
		break;
	case _vehicle_function_side_speed:
	{
		/* variables of their own to match the original's code */
		vector3f const *forward = &vehicle->forward;
		vector3f const *velocity = &vehicle->linear_velocity;

		result = vehicle_get_limit_fraction((real)fabs(triple_product3f(&vehicle->up, forward, velocity)),
			vehicle_get_control_limit(vehicle_index, _limit_speed));
		break;
	}
	case _vehicle_function_vertical_speed:
	{
		/* variables of their own to match the original's code */
		vector3f const *up = &vehicle->up;
		vector3f const *velocity = &vehicle->linear_velocity;
		real component = dot3f(velocity, up);

		result = vehicle_get_limit_fraction((real)fabs(component), vehicle_get_control_limit(vehicle_index, _limit_speed));
		break;
	}

	// The two sides of a differential drive have independent spin.
	case _vehicle_function_left_spin:
		result = vehicle_get_limit_fraction(vehicle->left_wheel_spin, definition->wheel_spin_period);
		break;
	case _vehicle_function_right_spin:
		result = vehicle_get_limit_fraction(vehicle->right_wheel_spin, definition->wheel_spin_period);
		break;
	case _vehicle_function_speed_minus_steering:
		result = vehicle_get_limit_fraction((real)fabs(vehicle->speed - vehicle->steering_angle),
			vehicle_get_control_limit(vehicle_index, _limit_speed));
		break;
	case _vehicle_function_speed_plus_steering:
		result = vehicle_get_limit_fraction((real)fabs(vehicle->steering_angle + vehicle->speed),
			vehicle_get_control_limit(vehicle_index, _limit_speed));
		break;
	case _vehicle_function_back_left_wheel_spin:
	case _vehicle_function_front_left_wheel_spin:
	case _vehicle_function_back_right_wheel_spin:
	case _vehicle_function_front_right_wheel_spin:
		result = vehicle_get_limit_fraction(vehicle->wheel_spin, definition->wheel_spin_period);
		break;
	case _vehicle_function_back_left_wheel_speed:
	case _vehicle_function_front_left_wheel_speed:
	case _vehicle_function_back_right_wheel_speed:
	case _vehicle_function_front_right_wheel_speed:
		result = vehicle_get_limit_fraction((real)fabs(vehicle->speed), vehicle_get_control_limit(vehicle_index, _limit_speed));
		break;
	case _vehicle_function_off_axis_speed_squared:
	{
		vector3f projection;
		vector3f rejection;

		vector3f_split_along_direction(&vehicle->linear_velocity, &vehicle->forward, &projection, &rejection);
		result = vehicle_get_limit_fraction(magnitude3d(&rejection), k_vehicle_off_axis_speed_limit);
		result *= result;
		break;
	}
	case _vehicle_function_turn_rate:
		result = vehicle->turn_rate_fraction;
		break;
	case _vehicle_function_lift:
		result = vehicle->lift_speed;
		break;

	// Without a geared drive, the input blends measured and commanded speed equally on the ground and follows
	// commanded speed alone after five ticks in the air.
	case _vehicle_function_engine:
	case _vehicle_function_powered_engine:
		if (definition->type == _vehicle_wheel_drive || definition->type == _vehicle_differential_drive)
		{
			result = vehicle_get_limit_fraction(vehicle->engine_angular_velocity, definition->maximum_angular_velocity);
		}
		else
		{
			/* Root tracking uses the displacement since the previous update directly, without dividing by dt.
			   The reference and the second lookup match the original's code. */
			bool const &tracked = word_flag_is_set(_vehicle_tracks_root_bit, &vehicle->driving_flags);
			vector3f const *measured_motion = tracked ? &vehicle->root_displacement : &vehicle->linear_velocity;
			bool use_root_speed = word_flag_is_set(_vehicle_tracks_root_bit, &vehicle->driving_flags);
			vehicle = VEHICLE_GET(vehicle_index);
			real speed = use_root_speed ? vehicle->root_speed : vehicle->speed;
			real moving = vehicle_get_limit_fraction((real)fabs(dot3f(&vehicle->forward, measured_motion)),
				vehicle_get_control_limit(vehicle_index, _limit_speed));
			real driven = vehicle_get_limit_fraction((real)fabs(speed), vehicle_get_control_limit(vehicle_index, _limit_forward));
			real blend = ((vehicle->airborne_ticks * k_vehicle_airborne_blend_rate) + 1.0f) * 0.5f;

			blend = PIN(blend, 0.0f, 1.0f);
			result = (1.0f - blend) * moving + blend * driven;
		}
		if (name == _vehicle_function_powered_engine && 0.0f >= vehicle->driver_power)
		{
			result = 0.0f;
			forced = false;
			break;
		}
		forced = true;
		break;
	case _vehicle_function_engine_speed:
		result = vehicle_get_limit_fraction(vehicle->engine_angular_velocity, definition->maximum_angular_velocity);
		break;
	case _vehicle_function_speed_turn_above_threshold:
		result = vehicle_get_limit_fraction(magnitude3d(&vehicle->linear_velocity), vehicle_get_control_limit(vehicle_index, _limit_forward));
		result = vehicle_get_limit_fraction(result * vehicle->turn_rate_fraction - k_vehicle_speed_turn_threshold,
			k_vehicle_speed_turn_threshold);
		break;
	case _vehicle_function_hover_compression:
		result = vehicle->average_hover_compression;
		break;
	case _animation_squad_spawn:
		result = unit_action_active(vehicle_index, _unit_request_squad_spawn) ? 1.0f : 0.0f;
		break;
	default:
		return false;
	}
	result = PIN(result, 0.0f, 1.0f);

	*value = result;
	*active = result > 0.0f || forced;
	return true;
}

// Returns whether a bit is set in a word of flags.
// @retail 0xf8070
inline bool __stdcall word_flag_is_set(long bit, word const *flags)
{
	return TEST_FIELD_BIT(*flags & (1 << bit));
}

/* Collects the units of up to 16 players on foot and their centers, and returns how many there are. */
PRIVATE __forceinline long vehicle_players_on_foot(long *unit_indices, point3f *centers)
{
	s_record_pool_iterator iterator;
	s_player_datum *player;
	long count = 0;

	iterator.data = g_player_records;
	iterator.index = NONE;
	while ((player = (s_player_datum *)data_iterator_next_inlined(&iterator)) != NULL && count < k_variant_player_limit)
	{
		if (player->unit_index != NONE &&
			OBJECT_DATUM_AT(player->unit_index)->parent_index == NONE)
		{
			unit_indices[count] = player->unit_index;
			centers[count] = OBJECT_DATUM_AT(player->unit_index)->bounds_center;
			count++;
		}
	}
	return count;
}

/* A walk over all vehicles and the one it has reached */
struct s_vehicle_iterator
{
	s_vehicle *vehicle;
	s_object_table_cursor cursor;
};

// Starts a walk restricted to vehicle objects.
PRIVATE inline void vehicle_iterator_new(s_object_table_cursor *cursor)
{
	cursor->signature = k_object_iterator_signature;
	cursor->type_mask = k_object_vehicle_flag;
	cursor->flags = 0;
	cursor->index = 0;
	cursor->object_index = NONE;
}

/* Returns true if a vehicle moving at least 1 unit per second is less than ten units from a player on foot.
   Such a vehicle blocks checkpoint_can_save. Writes the first matching vehicle index on success.
   On failure the index stays unchanged. */
// @retail 0xf7a60
bool __stdcall vehicle_find_moving_near_player(long *vehicle_index)
{
	long unit_indices[k_variant_player_limit];
	point3f centers[k_variant_player_limit];
	long count = vehicle_players_on_foot(unit_indices, centers);

	if (count > 0)
	{
		s_vehicle_iterator iterator;

		vehicle_iterator_new(&iterator.cursor);
		while ((iterator.vehicle = (s_vehicle *)object_advance_walk(&iterator.cursor)) != NULL)
		{
			short i;

			for (i = 0; i < count; i++)
			{
				if (OBJECT_DATUM_AT(unit_indices[i])->parent_index != iterator.cursor.object_index)
				{
					point3f const *center = &centers[i];
					real dx = iterator.vehicle->bounds_center.x - center->x;
					real dy = iterator.vehicle->bounds_center.y - center->y;
					real dz = iterator.vehicle->bounds_center.z - center->z;

					if (k_checkpoint_radius_squared > dz * dz + dy * dy + dx * dx &&
						iterator.vehicle->linear_velocity.i * iterator.vehicle->linear_velocity.i +
						iterator.vehicle->linear_velocity.j * iterator.vehicle->linear_velocity.j +
						iterator.vehicle->linear_velocity.k * iterator.vehicle->linear_velocity.k >= 1.0f)
					{
						*vehicle_index = iterator.cursor.object_index;
						return true;
					}
				}
			}
		}
	}
	return false;
}

CHECK_SIZE(s_object_region_state, 1 << k_damage_region_size_shift);

/* Returns true and writes the index of the first wreck with delayed damage pending less than ten units
   from a player's unit. Such a wreck blocks checkpoint_can_save. The search skips that unit's own
   parent vehicle. On failure the index stays unchanged. */
// @retail 0xf7ca0
bool __stdcall vehicle_find_wreck_pending_damage(long *vehicle_index)
{
	long unit_indices[k_variant_player_limit];
	point3f centers[k_variant_player_limit];
	s_record_pool_iterator iterator;
	s_player_datum *player;
	long count = 0;

	// Riders count here too. Only their own parent vehicle is exempt from the distance test.
	iterator.data = g_player_records;
	iterator.index = NONE;
	while ((player = (s_player_datum *)data_iterator_next_inlined(&iterator)) != NULL)
	{
		if (player->unit_index != NONE)
		{
			unit_indices[count] = player->unit_index;
			centers[count] = OBJECT_DATUM_AT(player->unit_index)->bounds_center;
			count++;
		}
	}

	if (count > 0)
	{
		s_vehicle_iterator iterator;

		vehicle_iterator_new(&iterator.cursor);
		while ((iterator.vehicle = (s_vehicle *)object_advance_walk(&iterator.cursor)) != NULL)
		{
			short i;

			for (i = 0; i < count; i++)
			{
				if (OBJECT_DATUM_AT(unit_indices[i])->parent_index != iterator.cursor.object_index)
				{
					point3f const *center = &centers[i];
					real dx = iterator.vehicle->bounds_center.x - center->x;
					real dy = iterator.vehicle->bounds_center.y - center->y;
					real dz = iterator.vehicle->bounds_center.z - center->z;

					if (k_checkpoint_radius_squared > dz * dz + dy * dy + dx * dx &&
						TEST_FIELD_BIT(VEHICLE_VITALITY_FLAGS(iterator.vehicle->vitality_flags)->body_depleted))
					{
						// This check blocks saving only while a delayed damage stage is pending.
						long region_count = (unsigned long)iterator.vehicle->region_states_size >> k_damage_region_size_shift;
						s_object_region_state const *regions = (s_object_region_state const *)((byte *)iterator.vehicle + iterator.vehicle->region_states_offset);
						long j;

						for (j = 0; j < region_count; j++)
						{
							if (regions[j].pending_ticks > 0)
							{
								*vehicle_index = iterator.cursor.object_index;
								return true;
							}
						}
					}
				}
			}
		}
	}
	return false;
}

/* Scales the velocity change from gravity by the tag's lift while the vehicle has driver power. On differential or wheel
   drive, if most contacts grip and gravity pulls against the up axis, only 45 percent of the perpendicular
   component remains. In flight, a positive boost fraction also scales gravity by one minus the absolute throttle. */
// @retail 0xf7ed0
void vehicle_scale_gravity(long vehicle_index, vector3f *gravity_change)
{
	s_vehicle *vehicle = (s_vehicle *)object_try_get(vehicle_index, k_object_vehicle_flag);

	if (vehicle->driver_power != 0.0f)
	{
		s_vehicle_tag_definition *definition = VEHICLE_DEFINITION_GET(vehicle);
		real scale = definition->physics.lift;

		gravity_change->i *= scale;
		gravity_change->j *= scale;
		gravity_change->k *= scale;
		switch (definition->type)
		{
		case _vehicle_differential_drive:
		case _vehicle_wheel_drive:
		{
			long contact_count = definition->physics.contact_count;

			if (contact_count > 0)
			{
				long gripping = 0;
				long i;

				// A clear bit means ground contact without sliding. A reset clears all bits until the first physics
				// step.
				for (i = 0; i < contact_count; i++)
				{
					if (!(vehicle->contact_flags & (1 << i)))
					{
						gripping++;
					}
				}
				if (gripping > contact_count >> 1)
				{
					vector3f const *up = &vehicle->up;
					real dot = up->i * gravity_change->i + up->j * gravity_change->j + up->k * gravity_change->k;

					// Grip reduces downhill pull without weakening gravity along the up axis.
					if (0.0f > dot)
					{
						vector3f into;

						into.i = up->i * dot;
						into.j = up->j * dot;
						into.k = up->k * dot;
						gravity_change->i = (gravity_change->i - into.i) * k_vehicle_gripping_gravity_scale + into.i;
						gravity_change->j = (gravity_change->j - into.j) * k_vehicle_gripping_gravity_scale + into.j;
						gravity_change->k = (gravity_change->k - into.k) * k_vehicle_gripping_gravity_scale + into.k;
					}
				}
			}
			break;
		}
		case _vehicle_flight:
			// Full forward or reverse throttle cancels gravity even while the boost fraction falls.
			if (unit_get_boost_fraction(vehicle_index) > 0.0f)
			{
				real damping = 1.0f - (vehicle->throttle >= 0.0f ? vehicle->throttle : 0.0f - vehicle->throttle);

				gravity_change->i *= damping;
				gravity_change->j *= damping;
				gravity_change->k *= damping;
			}
			break;
		}
	}
}

/* Turns a forward and an up vector in their own plane, by the sine and cosine of an angle. */
PRIVATE inline void vehicle_tilt(vector3f *forward, vector3f *up, real sine, real cosine)
{
	vector3f backward;

	vector3f_negate_inline(forward, &backward);
	forward->i = cosine * forward->i + sine * up->i;
	forward->j = cosine * forward->j + sine * up->j;
	forward->k = cosine * forward->k + sine * up->k;
	vehicle_turn_toward(&backward, sine, up, cosine);
}

/* Moves, steers and banks a flying vehicle for one tick. Diving raises the target speed, climbing lowers it
   and boost scales it. After the cooldown a trick can override the driver's aim. Boost skips separate
   sideways thrust except during rolls, when the sideways speed multiplier fades with trick progress. */
// @retail 0xf4800
void __stdcall vehicle_update_flight_physics(long vehicle_index, s_vehicle_physics_state *state)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	if (vehicle->trick_ticks > real_to_long(g_game_time_globals->ticks_per_second * g_vehicle_flight_trick_cooldown))
	{
		long trick = vehicle_get_requested_trick(vehicle_index);
		if (trick)
			vehicle_start_trick(vehicle_index, trick);
	}

	// The orientation uses the trick clock before it advances. On the first tick the trick is running
	// but the pilot's aim still supplies the target orientation.
	matrix3x3 facing;
	matrix3x3 trick_orientation;
	bool has_trick_orientation = vehicle_build_trick_orientation(vehicle_index, &facing, state, &trick_orientation);
	vehicle->trick_ticks = (byte)MIN(vehicle->trick_ticks + 1, (long)k_vehicle_counter_before_none);

	s_vehicle_tag_definition const *definition = VEHICLE_DEFINITION_GET(vehicle);
	vector3f const *forward = &vehicle->forward;
	// The 2D helpers use just the horizontal components of these 3D vectors.
	real pitch = (real)atan2(vehicle->forward.k, magnitude2d((vector2f const *)&vehicle->forward));

	// Climbing reduces the target speed. Diving increases it.
	real slope_scale = (0.0f > pitch ? 1.0f : -1.0f) * PIN(ABSOLUTE(pitch), 0.0f,
		k_flight_pitch_limit) * g_vehicle_flight_pitch_speed_scale * k_inverse_flight_pitch_limit + 1.0f;
	real scale = TEST_FIELD_BIT(VEHICLE_DRIVING_FLAGS(vehicle->driving_flags)->is_boosting) ?
		((definition->unit.boost.boost_peak_power - 1.0f) * unit_get_boost_fraction(vehicle_index)) + 1.0f : 1.0f;
	real maximum_speed = definition->speed.maximum * scale * slope_scale;

	vector3f linear_velocity;
	vector3f angular_velocity;
	object_root_read_velocities(vehicle_index, &linear_velocity, &angular_velocity);
	vector3d_from_points3d(&g_physics_globals->medium_velocity.xyz, &linear_velocity.xyz, &linear_velocity);

	// Approach the forward target relative to the surrounding medium.
	vector3f target;
	real speed_target = vehicle->controls.speed * scale * slope_scale;
	target.i = forward->i * speed_target;
	target.j = forward->j * speed_target;
	target.k = forward->k * speed_target;

	// The commanded share of the speed limit scales both acceleration limits. Boost without a trick or brake
	// uses the full limits.
	real fraction;
	if (TEST_FIELD_BIT(VEHICLE_DRIVING_FLAGS(vehicle->driving_flags)->is_boosting) && !has_trick_orientation &&
		!TEST_FIELD_BIT(VEHICLE_DRIVING_FLAGS(vehicle->driving_flags)->is_braking))
		fraction = 1.0f;
	else if (vehicle->controls.speed > 0.0f)
		fraction = k_vehicle_limit_epsilon > ABSOLUTE(maximum_speed)
			? 0.0f : vehicle->controls.speed / maximum_speed;
	else
		fraction = k_vehicle_limit_epsilon > ABSOLUTE(definition->speed.negative_limit)
			? 0.0f : -(vehicle->controls.speed / definition->speed.negative_limit);

	vector3f acceleration;
	vehicle_compute_limited_acceleration(&linear_velocity, &target, &acceleration, definition->speed.acceleration * fraction,
		definition->speed.deceleration * fraction, game_time_step());
	if (vehicle->controls.speed == 0.0f)
	{
		vector3f drift;
		vector3f_scale(&facing.left, dot3f(&facing.left, &linear_velocity), &drift);
		vector3d_from_points3d(&drift.xyz, &linear_velocity.xyz, &drift);
		drift.k = 0.0f;
		if (vector3f_normalize_get_length(&drift) != 0.0f)
		{
			vector3f push;
			vector3f_scale(&drift, 0.0f - ABSOLUTE(definition->speed.deceleration) * g_vehicle_flight_idle_deceleration_scale, &push);
			vector3f_add(&acceleration, &push, &acceleration);
		}
	}

	// At zero or reverse command, limit horizontal braking and leave vertical acceleration to lift.
	if (0.0f >= vehicle->controls.speed)
	{
		// Acceleration that would speed up an axis or carry it past rest is replaced by the negated velocity.
		// The test adds acceleration directly, without multiplying by the tick duration.
		vector3f velocity_plus_acceleration;
		vector3f_add(&acceleration, &linear_velocity, &velocity_plus_acceleration);
		for (long axis = 0; axis < (long)NUMBEROF(acceleration.n); axis++)
		{
			bool nonpositive_acceleration = 0.0f >= acceleration.n[axis];
			acceleration.n[axis] = (velocity_plus_acceleration.n[axis] >= 0.0f) == nonpositive_acceleration ?
				acceleration.n[axis] : 0.0f - linear_velocity.n[axis];
		}
		acceleration.k = 0.0f;
	}

	// Under boost, only rolls get separate sideways acceleration. Use the advanced trick clock.
	bool rolling = vehicle_is_performing_trick(vehicle_index) &&
		(vehicle->trick == _vehicle_roll_left || vehicle->trick == _vehicle_roll_right);
	if (!TEST_FIELD_BIT(VEHICLE_DRIVING_FLAGS(vehicle->driving_flags)->is_boosting) || rolling)
	{
		real side_scale = rolling ? (1.0f - vehicle_get_trick_progress(vehicle_index)) * g_vehicle_roll_lateral_speed_scale * scale : 1.0f;
		// Both sides use the forward speed limit, with a separate copy for each direction.
		real left_speed_limit = definition->speed.maximum * side_scale;
		real right_speed_limit = definition->speed.maximum * side_scale;
		real side_fraction;
		if (vehicle->controls.turn * side_scale > 0.0f)
			side_fraction = k_vehicle_limit_epsilon > ABSOLUTE(left_speed_limit)
				? 0.0f : vehicle->controls.turn * side_scale / left_speed_limit;
		else
			side_fraction = k_vehicle_limit_epsilon > ABSOLUTE(right_speed_limit)
				? 0.0f : -(vehicle->controls.turn * side_scale / right_speed_limit);

		vector3f side_target;
		vector3f_scale(&facing.left, vehicle->controls.turn * side_scale, &side_target);
		real side_speed = dot3f(&facing.left, &linear_velocity);
		vector3f side_velocity;
		vector3f_scale(&facing.left, side_speed, &side_velocity);
		vector3f side_acceleration;
		vehicle_compute_limited_acceleration(&side_velocity, &side_target, &side_acceleration, definition->slide.acceleration * side_fraction,
			(side_fraction * side_scale) * definition->slide.deceleration, game_time_step());
		vector3f replaced_side_acceleration;
		vector3f_scale(&facing.left, dot3f_kij(&facing.left, &acceleration) * side_fraction, &replaced_side_acceleration);
		vector3d_from_points3d(&replaced_side_acceleration.xyz, &acceleration.xyz, &acceleration);
		vector3f_add(&side_acceleration, &acceleration, &acceleration);
		if (vehicle->controls.turn == 0.0f)
		{
			real limit = ABSOLUTE(side_speed);
			real clamped = PIN(g_vehicle_flight_idle_deceleration_scale * definition->slide.deceleration, -limit, limit);
			vector3f push;
			vector3f_scale(&facing.left, 0.0f > side_speed ? clamped : -clamped, &push);
			vector3f_add(&push, &acceleration, &acceleration);
		}
	}

	real horizontal_speed = magnitude2d((vector2f const *)&linear_velocity);
	/* Lift uses the largest of horizontal speed and the two commanded speed magnitudes. It rises
	   from none at 0.5 units per second to full at 1.5.
	   With zero forward command and no trick orientation, rising through the medium cuts lift
	   by up to 20 percent at one unit per second. */
	real lift = MAX(ABSOLUTE(vehicle->controls.speed), MAX(ABSOLUTE(vehicle->controls.turn),
		horizontal_speed)) - g_vehicle_flight_lift_min_speed;
	lift = MIN(MAX(0.0f, lift), g_vehicle_flight_lift_max_speed) / (g_vehicle_flight_lift_max_speed - g_vehicle_flight_lift_min_speed);
	lift = PIN(lift, 0.0f, 1.0f);
	if (vehicle->controls.speed == 0.0f && !has_trick_orientation)
		lift = lift * (1.0f - PIN(linear_velocity.k, 0.0f, 1.0f) * k_flight_idle_lift_reduction);
	lift = PIN(lift, 0.0f, 1.0f);
	lift *= definition->physics.lift;
	acceleration.k += lift * g_physics_globals->gravity;

	vector3f force;
	vector3f_scale(&acceleration, state->mass * vehicle->driver_power, &force);

	// Build the target orientation from the trick or the pilot's aim.
	// The model uses maximum_turn_rate to normalize measured spin. The steering calculation
	// uses a separate copy, turn_rate_limit, to scale the angle still to turn.
	real maximum_turn_rate = definition->maximum_turn_rate * k_radians_per_degree;
	real turn_rate_limit = definition->maximum_turn_rate * k_radians_per_degree;
	matrix3x3 current;
	current.forward = vehicle->forward;
	cross3f_staged(&vehicle->up, &vehicle->forward, &current.left);
	current.up = vehicle->up;

	matrix3x3 desired;
	if (has_trick_orientation)
	{
		desired = trick_orientation;
	}
	else
	{
		desired.forward = vehicle->facing_goal;
		vector3f_add_scaled(g_real_math_up3d, &desired.forward, 0.0f - desired.forward.k, &desired.up);
		if (normalize3d(&desired.up) == 0.0f)
			desired.up = *g_real_math_forward3d;
	}
	// A controlled vehicle takes no driver. Unless an actor controls it, it pitches by the tag's angle.
	if (TEST_FIELD_BIT(VEHICLE_UNIT_FLAGS(vehicle->state_flags)->is_controlled) && !unit_is_controlled_by_actor(vehicle_index))
	{
		vehicle_tilt(&desired.forward, &desired.up, (real)sin(definition->unmanned_pitch), (real)cos(definition->unmanned_pitch));
	}

	// Bank with turn and slide except during a loop after its first tick.
	if (!has_trick_orientation || vehicle->trick != _vehicle_loop)
	{
		// The left steering limit scales the bank angle without capping it.
		real bank_angle_scale = definition->steering_angles.lo * k_radians_per_degree;
		real speed_ratio = k_vehicle_limit_epsilon > definition->speed.maximum
			? 0.0f : ABSOLUTE(vehicle->controls.speed) / definition->speed.maximum;
		real steering_ratio = k_vehicle_limit_epsilon > bank_angle_scale
			? 0.0f : vehicle->controls.steering_angle / bank_angle_scale;
		real steering = (real)fabs(steering_ratio);
		real slide_ratio = k_vehicle_limit_epsilon > definition->slide.maximum
			? 0.0f : vehicle->controls.turn / definition->slide.maximum;
		// Drift is the horizontal cross product of the target forward vector and velocity. Magnitudes below
		// 0.001 become zero. Steering sets a minimum for the remaining magnitudes.
		real band = ABSOLUTE(steering) * k_flight_drift_band_scale;
		real drift = cross_product2d((vector2f const *)&desired.forward, (vector2f const *)&linear_velocity);
		if (k_flight_drift_threshold > ABSOLUTE(drift))
			drift = 0.0f;
		else if (0.0f > drift)
			drift = MIN(drift + band, 0.0f) - band;
		else
			drift = MAX(0.0f, drift - band) + band;
		real turn_bank = MAX(speed_ratio, steering) / maximum_speed * drift * bank_angle_scale;
		real slide_bank = slide_ratio * bank_angle_scale * -k_flight_slide_bank_scale;
		real bank;
		if (0.0f > slide_bank)
			bank = 0.0f > turn_bank ? MIN(turn_bank, slide_bank) : slide_bank + turn_bank;
		else
			bank = turn_bank >= 0.0f ? MAX(turn_bank, slide_bank) : slide_bank + turn_bank;
		vector3f side;
		cross3f(&desired.forward, &desired.up, &side);
		vehicle_turn_toward(&side, (real)(sin(bank)), &desired.up, (real)cos(bank));
	}
	cross3f_staged(&desired.up, &desired.forward, &desired.left);

	// Choose the requested spin along the shorter arc to the target.
	quaternionf rotation;
	vector3f axis;
	real angle;
	matrix3x3_swap_rows_and_columns(&current, &current);
	quaternion_from_matrix3x3(matrix3x3_concatenate(&desired, &current, &trick_orientation), &rotation);
	axis = rotation.vector;
	angle = (real)atan2(normalize3d(&axis), rotation.w) * 2.0f;
	if (angle > g_vector_half_turn_radians)
	{
		vector3f_negate_inline(&axis, &axis);
		angle = g_vector_full_turn_radians - angle;
	}

	// The requested spin grows with the angle and reaches the tag's turn rate at half a turn.
	real rate = angle * turn_rate_limit * k_flight_turn_scale;
	vector3f spin;
	vector3f_scale(&axis, rate, &spin);
	vector3d_from_points3d(&vehicle->angular_velocity.xyz, &spin.xyz, &spin);
	vector3f_scale(&spin, 1.0f / game_time_step(), &spin);

	// The main body's inertia is in its own axes. Rotating it into world axes lets us
	// convert the angular acceleration in spin to a torque about the same world axes.
	matrix3x3 inertia;
	matrix3x3 orientation = state->matrix.rotation;
	matrix3x3_concatenate(&orientation, &state->local_inertia_tensor, &inertia);
	matrix3x3_concatenate(&inertia, matrix3x3_swap_rows_and_columns(&orientation, &orientation), &inertia);

	vector3f torque;
	matrix3x3_rotate_vector(&inertia, &spin, &torque);
	torque.i *= definition->turn_torque_scale * vehicle->driver_power;
	torque.j *= definition->turn_torque_scale * vehicle->driver_power;
	torque.k *= definition->turn_torque_scale * vehicle->driver_power;

	// Smooth the measured angular speed as a fraction of the maximum turn rate for the model.
	real spin_ratio = (real)(sqrt(length_sq3f(&vehicle->angular_velocity)) / maximum_turn_rate);
	real change;
	if (spin_ratio > vehicle->turn_rate_fraction)
	{
		real remaining = 1.0f - vehicle->turn_rate_fraction;
		change = PIN(remaining * remaining * k_flight_turn_rise_scale, k_flight_turn_minimum_rise, k_flight_turn_maximum_rise);
		change = MIN(spin_ratio - vehicle->turn_rate_fraction, change);
	}
	else
	{
		change = -MAX(vehicle->turn_rate_fraction * vehicle->turn_rate_fraction * k_flight_turn_fall_scale,
			k_flight_turn_minimum_fall);
		change = MAX(spin_ratio - vehicle->turn_rate_fraction, change);
	}
	vehicle->turn_rate_fraction += change;
	for (long point = 0; point < state->definition->hover_point_count; point++)
		state->points[point].driver_power_scale = vehicle->driver_power;
	vehicle_apply_physics_step(vehicle_index, state, 0.0f, &force, &torque);
}

/* Counts consecutive ticks with body or ground contact, in the air without contact and with inverted contact.
   A hover point touching alone resets all three counters. Inverted contact requires up.k below
   zero, or below -0.075 in flight. All three counters stop at 255. */
// @retail 0xf6bd0
void __stdcall vehicle_update_contact_timers(long vehicle_index, s_vehicle_physics_state *state)
{
	s_vehicle *vehicle = VEHICLE_GET(vehicle_index);
	s_vehicle_tag_definition *definition = VEHICLE_DEFINITION_GET(vehicle);
	real inverted_contact_threshold = definition->type == _vehicle_flight ? -k_flight_inversion_limit : 0.0f;
	bool touching = false;
	long i;

	// One hover point touching down ends the airborne count.
	if (vehicle->airborne_ticks < k_vehicle_counter_max)
	{
		vehicle->airborne_ticks++;
	}
	for (i = 0; i < definition->physics.hover_point_count; i++)
	{
		if (state->points[i].touching)
		{
			vehicle->airborne_ticks = 0;
			break;
		}
	}
	// Only ground or body contact starts the contact timer.
	for (i = 0; i < definition->physics.contact_count; i++)
	{
		if (state->contacts[i].touching)
		{
			touching = true;
			break;
		}
	}
	if ((vehicle->physlib_component_index != NONE &&
		physlib_component_get(vehicle->physlib_component_index)->contacts.size) || touching)
	{
		if (vehicle->contact_ticks < k_vehicle_counter_max)
		{
			vehicle->contact_ticks++;
		}
		vehicle->airborne_ticks = 0;
		// Inverted contact must last for consecutive ticks.
		if (inverted_contact_threshold > vehicle->up.k)
		{
			if (vehicle->inverted_contact_ticks < k_vehicle_counter_max)
			{
				vehicle->inverted_contact_ticks++;
			}
			return;
		}
	}
	else
	{
		vehicle->contact_ticks = 0;
	}
	vehicle->inverted_contact_ticks = 0;
}

// What the game knows of the vehicle type: the size of a vehicle, its lists in the scenario and its callbacks.
// This is s_object_type_definition from object_dispatch.h with the callbacks as one array in the same order.
struct s_vehicle_type_definition_view
{
	char const *name;
	long group_tag;
	short datum_size;
	short scenario_datums_offset;
	short scenario_palette_offset;
	short scenario_datum_size;
	void *functions[k_vehicle_callback_count];
	void *type_hierarchy[k_object_type_hierarchy_size]; // Object, unit, vehicle, then NULL entries.
	s_object_type_definition *next;
};

// The placements refer to entries in the palette of vehicle types available on this map.
struct s_vehicle_scenario
{
	byte unknown00[0x70];
	s_tag_array placements;
	s_tag_array palette;
};
CHECK_OFFSET(s_vehicle_scenario, placements, 0x70);
CHECK_OFFSET(s_vehicle_scenario, palette, 0x78);
CHECK_SIZE(s_vehicle_type_definition_view, sizeof(s_object_type_definition));
CHECK_OFFSET(s_vehicle_type_definition_view, type_hierarchy, offsetof(s_object_type_definition, type_hierarchy));
CHECK_OFFSET(s_vehicle_type_definition_view, next, offsetof(s_object_type_definition, next));

s_vehicle_type_definition_view g_object_type_vehicle =
{
	"vehicle",
	_tag_code_vehicle,
	sizeof(s_vehicle),
	offsetof(s_vehicle_scenario, placements),
	offsetof(s_vehicle_scenario, palette),
	sizeof(s_scenario_unit_placement),
	{
		(void *)callback_empty, (void *)callback_empty, (void *)callback_empty, (void *)callback_empty,
		NULL, NULL, NULL, (void *)vehicle_create,
		(void *)vehicle_place, NULL, NULL, NULL,
		(void *)vehicle_on_simulation_tick, NULL, NULL, (void *)vehicle_query_function_value,
		NULL, NULL, NULL, NULL,
		NULL, NULL, NULL, (void *)vehicle_adjust_node_orientations,
		NULL, NULL, (void *)vehicle_on_physics_detached, NULL,
		(void *)callback_ignore_argument
	},
	{ &g_object_type_base, &g_object_type_unit, &g_object_type_vehicle }
};
