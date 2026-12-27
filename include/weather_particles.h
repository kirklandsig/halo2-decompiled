/* The weather tag supplies wind, particles and drifting fog. s_weather_definition at the end of this file ties
   the three together. Each player sees a separate slice of the particles and tracks the fog layers from
   their own camera. */

#ifndef WEATHER_PARTICLES_H
#define WEATHER_PARTICLES_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "real_math_types.h"
#include "geometry_cache.h"
#include "tag_links.h"
#include "globals.h"

enum { k_weather_layer_count = 3 };

#define k_weather_default_minimum_wind_divisor 0.1f
#define k_weather_default_maximum_wind_divisor 0.8f

/* Each view tracks the positions, fades and drift of three fog layers. */
struct s_weather_layer_motion
{
	real fades[k_weather_layer_count];
	byte unknown0c[0xc];
	real depths[k_weather_layer_count];  /* fractions of the distance from nearest to farthest */
	point3f camera;
	point2f offsets[k_weather_layer_count];  /* accumulated displacement in screen space */
	real sizes[k_weather_layer_count];
	real phase;  /* camera travel wrapped to one cycle */
	byte unknown58[4];
	real gain;
	real weather_fade;  /* current weather strength, multiplied by gain when drawn */
	vector3f jitter[k_weather_layer_count];
	real maximum_speeds[k_weather_layer_count];  /* lengths of the initial velocities */
};
CHECK_SIZE(s_weather_layer_motion, 0x94);
CHECK_OFFSET(s_weather_layer_motion, fades, 0);
CHECK_OFFSET(s_weather_layer_motion, offsets, 0x30);
CHECK_OFFSET(s_weather_layer_motion, sizes, 0x48);
CHECK_OFFSET(s_weather_layer_motion, phase, 0x54);
CHECK_OFFSET(s_weather_layer_motion, gain, 0x5c);
CHECK_OFFSET(s_weather_layer_motion, weather_fade, 0x60);
CHECK_OFFSET(s_weather_layer_motion, jitter, 0x64);
CHECK_OFFSET(s_weather_layer_motion, maximum_speeds, 0x88);

/* Each view keeps the world centers of its fog layers for the next update. */
struct s_weather_layer_view
{
	point3f positions[k_weather_layer_count];
	s_weather_layer_motion motion;
};
CHECK_SIZE(s_weather_layer_view, 0xb8);
CHECK_OFFSET(s_weather_layer_view, motion, 0x24);

/* A fog bank in the weather tag. All views share the layer velocities. */
struct s_weather_layers
{
	s_tag_reference textures[k_weather_layer_count];
	real initial_depth_fractions[k_weather_layer_count];  /* 0 at nearest, 1 at farthest */
	vector3f velocities[k_weather_layer_count];
	real sizes[k_weather_layer_count];
	byte unknown54[0x24];
	real nearest;  /* near and far distances from the camera in world units */
	real farthest;
	real ramp_start;  /* start and end of the fog's fade across scene depth, in world units */
	real ramp_end;
	real strengths[k_weather_layer_count];
	struct
	{
		dword cycle : 1;  /* wrap layers and fade them at both ends */
		dword reset_depth_fractions : 1;  /* place layers at quarter intervals */
		dword scale_size : 1;  /* scale by the view radius at the layer */
	} flags;
	color3f final_color;
	byte unknowna4[0x18];
	real inertias[k_weather_layer_count];  /* divide wind and gravity by the inertia only when it exceeds 0.0001 */
	s_weather_layer_view views[k_local_player_limit];
};
CHECK_SIZE(s_weather_layers, 0x3a8);
CHECK_OFFSET(s_weather_layers, textures, 0);
CHECK_OFFSET(s_weather_layers, initial_depth_fractions, 0x18);
CHECK_OFFSET(s_weather_layers, velocities, 0x24);
CHECK_OFFSET(s_weather_layers, sizes, 0x48);
CHECK_OFFSET(s_weather_layers, ramp_start, 0x80);
CHECK_OFFSET(s_weather_layers, ramp_end, 0x84);
CHECK_OFFSET(s_weather_layers, final_color, 0x98);
CHECK_OFFSET(s_weather_layers, views, 0xc8);

/* The draw reads one vertex per particle. Lines use the velocity to find the other endpoint. */
struct s_weather_particle_vertex
{
	point3f position;
	real size;
	dword color;  /* packed color. Lines replace the alpha at each end */
};
CHECK_SIZE(s_weather_particle_vertex, 0x14);
CHECK_OFFSET(s_weather_particle_vertex, position, 0x0);
CHECK_OFFSET(s_weather_particle_vertex, size, 0xc);
CHECK_OFFSET(s_weather_particle_vertex, color, 0x10);

/* Motion paired with a vertex in the particle block. Jitter varies the wind along each axis. */
struct s_weather_particle_motion
{
	vector3f velocity;
	real jitter_x;
	real jitter_y;
	real jitter_z;
	real wind_divisor;  /* divides the wind force before gravity is applied */
	real age;  /* seconds, -1 while unused. Drawing starts above zero */
};
CHECK_SIZE(s_weather_particle_motion, 0x20);
CHECK_OFFSET(s_weather_particle_motion, velocity, 0x0);
CHECK_OFFSET(s_weather_particle_motion, jitter_x, 0xc);
CHECK_OFFSET(s_weather_particle_motion, jitter_y, 0x10);
CHECK_OFFSET(s_weather_particle_motion, jitter_z, 0x14);
CHECK_OFFSET(s_weather_particle_motion, wind_divisor, 0x18);
CHECK_OFFSET(s_weather_particle_motion, age, 0x1c);

/* The first block of a volume holds parallel arrays divided equally among local players. */
struct s_weather_particle_block
{
	long count;
	s_weather_particle_vertex *vertices;
	long unknown08;
	s_weather_particle_motion *particles;
};
CHECK_SIZE(s_weather_particle_block, 0x10);
CHECK_OFFSET(s_weather_particle_block, count, 0x0);
CHECK_OFFSET(s_weather_particle_block, vertices, 0x4);
CHECK_OFFSET(s_weather_particle_block, particles, 0xc);

/* Box dimensions in world units. Particles wrap across the full width and height about the view
   center and from the camera to depth ahead. Spawning uses these same values as half extents. */
struct s_weather_particle_extent
{
	real width;
	real height;
	real depth;
	real exclusion;  /* radius around the camera where particles are removed */
};
CHECK_SIZE(s_weather_particle_extent, 0x10);
CHECK_OFFSET(s_weather_particle_extent, width, 0x0);
CHECK_OFFSET(s_weather_particle_extent, height, 0x4);
CHECK_OFFSET(s_weather_particle_extent, depth, 0x8);
CHECK_OFFSET(s_weather_particle_extent, exclusion, 0xc);

/* One group of points or lines in the weather tag. The geometry cache supplies its particle block. */
struct s_weather_particle_volume
{
	byte unknown00[0x4];
	long bitmap_index;
	s_weather_particle_extent extent;
	real maximum_speed;  /* world units per second */
	real minimum_wind_divisor;
	real maximum_wind_divisor;
	real minimum_size;
	real maximum_size;
	byte unknown2c[0x4];
	vector3f initial_velocity;  /* each component scaled independently by a random fraction */
	byte unknown3c[0x4];
	s_geometry_block_info geometry;
	long block_count;
	s_weather_particle_block *blocks;
	short type;  /* 2 draws lines, other values draw point sprites */
	byte unknown6e[0x2];
	real first_alpha;  /* trailing end of a line */
	real second_alpha;  /* current particle position */
	real trail_length;  /* multiple of the distance traveled this frame */
	real width;  /* line width in pixels */
	real elapsed;  /* seconds accumulated across updates of this volume, once per view that updates it */
	byte unknown84[0x2];
	byte initialized;
	byte unknown87[0x1];
	/* The game never reads this value. */
	real unknown88;  /* set to 1 when the volume is initialized */
};
CHECK_SIZE(s_weather_particle_volume, 0x8c);
CHECK_OFFSET(s_weather_particle_volume, bitmap_index, 0x4);
CHECK_OFFSET(s_weather_particle_volume, extent, 0x8);
CHECK_OFFSET(s_weather_particle_volume, maximum_speed, 0x18);
CHECK_OFFSET(s_weather_particle_volume, minimum_wind_divisor, 0x1c);
CHECK_OFFSET(s_weather_particle_volume, maximum_wind_divisor, 0x20);
CHECK_OFFSET(s_weather_particle_volume, minimum_size, 0x24);
CHECK_OFFSET(s_weather_particle_volume, maximum_size, 0x28);
CHECK_OFFSET(s_weather_particle_volume, initial_velocity, 0x30);
CHECK_OFFSET(s_weather_particle_volume, geometry, 0x40);
CHECK_OFFSET(s_weather_particle_volume, block_count, 0x64);
CHECK_OFFSET(s_weather_particle_volume, blocks, 0x68);
CHECK_OFFSET(s_weather_particle_volume, type, 0x6c);
CHECK_OFFSET(s_weather_particle_volume, first_alpha, 0x70);
CHECK_OFFSET(s_weather_particle_volume, second_alpha, 0x74);
CHECK_OFFSET(s_weather_particle_volume, trail_length, 0x78);
CHECK_OFFSET(s_weather_particle_volume, width, 0x7c);
CHECK_OFFSET(s_weather_particle_volume, elapsed, 0x80);
CHECK_OFFSET(s_weather_particle_volume, initialized, 0x86);
CHECK_OFFSET(s_weather_particle_volume, unknown88, 0x88);

/* The two arrays of a weather definition, one of particle volumes and one of fog banks. */
struct s_weather_groups
{
	long particle_volume_count;
	byte *particle_volumes;  /* an array of s_weather_particle_volume */
	long fog_bank_count;
	byte *fog_banks;  /* an array of s_weather_layers */
};
CHECK_SIZE(s_weather_groups, 0x10);
CHECK_OFFSET(s_weather_groups, particle_volume_count, 0x0);
CHECK_OFFSET(s_weather_groups, particle_volumes, 0x4);
CHECK_OFFSET(s_weather_groups, fog_bank_count, 0x8);
CHECK_OFFSET(s_weather_groups, fog_banks, 0xc);

/* Wind shared by particles and fog. A random change in speed and a gust along two axes produce velocity. */
struct s_vector_perturbation
{
	dword unknown00;
	vector3f direction;
	real speed_spread;
	real speed_minimum;
	real speed_maximum;
	real speed_fraction;  /* 0 to 1 between minimum and maximum */
	vector3f velocity;
	vector3f base_direction;
	real direction_spread;
	real magnitude_spread;
	dword unknown40;
	real magnitude;
	real direction_scale;
	real first_fraction;  /* -1 to 1 along first_axis */
	real second_fraction;  /* -1 to 1 along second_axis */
	real magnitude_fraction;  /* 0 to 1 of the gust magnitude */
	vector3f first_axis;
	vector3f second_axis;
	vector3f perturbation;
	real step_scale;
	vector3f jitter_force;
	real gravity;
	byte unknown90[8];
	real step;  /* step_scale times elapsed seconds for this update */
};
CHECK_SIZE(s_vector_perturbation, 0x9c);
CHECK_OFFSET(s_vector_perturbation, direction, 0x4);
CHECK_OFFSET(s_vector_perturbation, speed_spread, 0x10);
CHECK_OFFSET(s_vector_perturbation, speed_minimum, 0x14);
CHECK_OFFSET(s_vector_perturbation, speed_maximum, 0x18);
CHECK_OFFSET(s_vector_perturbation, speed_fraction, 0x1c);
CHECK_OFFSET(s_vector_perturbation, velocity, 0x20);
CHECK_OFFSET(s_vector_perturbation, base_direction, 0x2c);
CHECK_OFFSET(s_vector_perturbation, direction_spread, 0x38);
CHECK_OFFSET(s_vector_perturbation, magnitude_spread, 0x3c);
CHECK_OFFSET(s_vector_perturbation, magnitude, 0x44);
CHECK_OFFSET(s_vector_perturbation, direction_scale, 0x48);
CHECK_OFFSET(s_vector_perturbation, first_fraction, 0x4c);
CHECK_OFFSET(s_vector_perturbation, second_fraction, 0x50);
CHECK_OFFSET(s_vector_perturbation, magnitude_fraction, 0x54);
CHECK_OFFSET(s_vector_perturbation, first_axis, 0x58);
CHECK_OFFSET(s_vector_perturbation, second_axis, 0x64);
CHECK_OFFSET(s_vector_perturbation, perturbation, 0x70);
CHECK_OFFSET(s_vector_perturbation, step_scale, 0x7c);
CHECK_OFFSET(s_vector_perturbation, jitter_force, 0x80);
CHECK_OFFSET(s_vector_perturbation, gravity, 0x8c);
CHECK_OFFSET(s_vector_perturbation, step, 0x98);

/* A weather definition groups particle volumes and fog layers with the wind that moves them. */
struct s_weather_definition
{
	s_weather_groups groups;
	s_vector_perturbation wind;
	real fade_distance;  /* portal distance in world units at which nearby, unwrapped points fade out */
};
CHECK_SIZE(s_weather_definition, 0xb0);
CHECK_OFFSET(s_weather_definition, groups, 0x0);
CHECK_OFFSET(s_weather_definition, wind, 0x10);
CHECK_OFFSET(s_weather_definition, fade_distance, 0xac);

#endif
