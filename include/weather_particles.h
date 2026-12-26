#ifndef WEATHER_PARTICLES_H
#define WEATHER_PARTICLES_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "real_math_types.h"
#include "geometry_cache.h"
#include "tag_links.h"

enum { k_weather_layer_count = 3 };

/* Each view tracks the positions, fades and drift of three fog layers. */
struct s_weather_layer_motion
{
    real fades[3];
    byte unknown0c[0xc];
    real depths[3];
    point3f camera;
    point2f offsets[3];
    real sizes[3];
    real phase;
    byte unknown58[4];
    real gain;
    real time;
    vector3f jitter[3];
    real maximum_speeds[3];
};

CHECK_SIZE(s_weather_layer_motion, 0x94);
CHECK_OFFSET(s_weather_layer_motion, fades, 0);
CHECK_OFFSET(s_weather_layer_motion, offsets, 0x30);
CHECK_OFFSET(s_weather_layer_motion, sizes, 0x48);
CHECK_OFFSET(s_weather_layer_motion, phase, 0x54);
CHECK_OFFSET(s_weather_layer_motion, gain, 0x5c);
CHECK_OFFSET(s_weather_layer_motion, time, 0x60);
CHECK_OFFSET(s_weather_layer_motion, jitter, 0x64);
CHECK_OFFSET(s_weather_layer_motion, maximum_speeds, 0x88);

struct s_weather_layer_view
{
    point3f positions[3];
    s_weather_layer_motion motion;
};

struct s_weather_layers
{
    s_tag_reference textures[3];
    real times[3];
    vector3f velocities[3];
    real sizes[3];
    byte unknown54[0x24];
    real nearest;
    real farthest;
    real ramp_start, ramp_end;
    real strengths[3];
    struct
    {
        dword cycle : 1;
        dword reset_times : 1;
        dword scale_size : 1;
    } flags;
    color3f final_color;
    byte unknowna4[0x18];
    real inertias[3];
    s_weather_layer_view views[4];
};

CHECK_SIZE(s_weather_layer_view, 0xb8);
CHECK_OFFSET(s_weather_layer_view, motion, 0x24);
CHECK_SIZE(s_weather_layers, 0x3a8);
CHECK_OFFSET(s_weather_layers, textures, 0);
CHECK_OFFSET(s_weather_layers, velocities, 0x24);
CHECK_OFFSET(s_weather_layers, sizes, 0x48);
CHECK_OFFSET(s_weather_layers, ramp_start, 0x80);
CHECK_OFFSET(s_weather_layers, ramp_end, 0x84);
CHECK_OFFSET(s_weather_layers, final_color, 0x98);
CHECK_OFFSET(s_weather_layers, views, 0xc8);
/* Wind accelerates a particle by the force divided by wind_divisor. Gravity is applied separately.
   Age is in seconds, or -1 while unused. The jitters vary the wind along each axis. */
#define k_weather_default_minimum_wind_divisor 0.1f
#define k_weather_default_maximum_wind_divisor 0.8f

struct s_weather_particle_vertex
{
    point3f position;
    real size;
    dword color;
};
CHECK_SIZE(s_weather_particle_vertex, 0x14);
CHECK_OFFSET(s_weather_particle_vertex, position, 0x0);
CHECK_OFFSET(s_weather_particle_vertex, size, 0xc);
CHECK_OFFSET(s_weather_particle_vertex, color, 0x10);

struct s_weather_particle_motion
{
    vector3f velocity;
    real jitter_x, jitter_y, jitter_z;
    real wind_divisor, age;
};
CHECK_SIZE(s_weather_particle_motion, 0x20);
CHECK_OFFSET(s_weather_particle_motion, velocity, 0x0);
CHECK_OFFSET(s_weather_particle_motion, jitter_x, 0xc);
CHECK_OFFSET(s_weather_particle_motion, jitter_y, 0x10);
CHECK_OFFSET(s_weather_particle_motion, jitter_z, 0x14);
CHECK_OFFSET(s_weather_particle_motion, wind_divisor, 0x18);
CHECK_OFFSET(s_weather_particle_motion, age, 0x1c);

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

struct s_weather_particle_extent
{
	real width;
	real height;
	real depth;
	real exclusion;
};
CHECK_SIZE(s_weather_particle_extent, 0x10);
CHECK_OFFSET(s_weather_particle_extent, width, 0x0);
CHECK_OFFSET(s_weather_particle_extent, height, 0x4);
CHECK_OFFSET(s_weather_particle_extent, depth, 0x8);
CHECK_OFFSET(s_weather_particle_extent, exclusion, 0xc);

struct s_weather_particle_volume
{
	byte unknown00[0x4];
	long bitmap_index;
	s_weather_particle_extent extent;
	real maximum_speed;
	real minimum_wind_divisor;
	real maximum_wind_divisor;
	real minimum_size;
	real maximum_size;
	byte unknown2c[0x4];
	vector3f initial_velocity;
	byte unknown3c[0x4];
	s_geometry_block_info geometry;
	long block_count;
	s_weather_particle_block *blocks;
	short type;
	byte unknown6e[0x2];
	real first_alpha;
	real second_alpha;
	real trail_length;
	real width;
	real elapsed;
	byte unknown84[0x2];
	byte initialized;
	byte unknown87[0x1];
	real unknown88;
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

struct s_weather_groups
{
	long count;
	byte *entries;
	long large_count;
	byte *large_entries;
};
CHECK_SIZE(s_weather_groups, 0x10);
CHECK_OFFSET(s_weather_groups, count, 0x0);
CHECK_OFFSET(s_weather_groups, entries, 0x4);
CHECK_OFFSET(s_weather_groups, large_count, 0x8);
CHECK_OFFSET(s_weather_groups, large_entries, 0xc);

struct s_vector_perturbation
{
	dword unknown00;
	vector3f direction;
	real speed_spread;
	real speed_minimum;
	real speed_maximum;
	real speed_fraction;
	vector3f velocity;
	vector3f base_direction;
	real direction_spread;
	real magnitude_spread;
	dword unknown40;
	real magnitude;
	real direction_scale;
	real first_fraction;
	real second_fraction;
	real magnitude_fraction;
	vector3f first_axis;
	vector3f second_axis;
	vector3f perturbation;
	real step_scale;
	vector3f jitter_force;
	real gravity;
	byte unknown90[8];
	real step;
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
    real fade_distance;
};
CHECK_SIZE(s_weather_definition, 0xb0);
CHECK_OFFSET(s_weather_definition, groups, 0x0);
CHECK_OFFSET(s_weather_definition, wind, 0x10);
CHECK_OFFSET(s_weather_definition, fade_distance, 0xac);

#endif
