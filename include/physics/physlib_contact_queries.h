/* Contact queries in the physics world: the ground under a vehicle's spheres, the hits of a ray
   and the closest points on two physics components.
   Vehicle ground forces use one result per contact sphere. Its distance is the signed separation
   plus the sphere radius. A ray callback uses a fraction of the ray. */

#ifndef PHYSLIB_CONTACT_QUERIES_H
#define PHYSLIB_CONTACT_QUERIES_H

#include "base_definitions.h"
#include "query_node.h"
#include "real_math_types.h"
#include "impacts.h"

struct s_query_hit;

/* A ray collector lowers the fraction as it accepts closer hits. */
class c_query_callback
{
public:
	virtual void query(s_node *node, s_query_hit const *hit) = 0;
	virtual ~c_query_callback() {}
	real fraction; // Ray cutoff. Can start at an earlier hit and fall to zero for an any-hit query.
};

/* The vehicle keeps one result per ground sphere. Check found before using the point or normal. */
struct s_query_batch_result
{
	bool found;
	byte unknown01[3];
	real distance; // Distance from the sphere center in world units, FLT_MAX on a miss
	c_surface_material_index material;
	byte unknown0a[2];
	point3f position;
	vector3f normal;
	long hit_component_index; // NONE for a collision surface, a body without a component or a miss
	long hit_rigid_body_index; // Body within the hit component, or NONE
	bool has_surface_velocity;
	byte unknown2d[3];
	vector3f surface_vector; // World units per second when has_surface_velocity is set
};

/* Finds the nearest eligible ground contact for each sphere whose contact normal has an upward
   component greater than minimum_normal_z.
   Initializes count results to misses, even without a query shape.
   A closer candidate can change the material or surface velocity even if rejected.
   A level surface can also leave its plane normal in normal if the slope test fails.
   An accepted candidate stores the contact normal. */
void __stdcall physlib_component_query_ground_contacts(
	long component_index, real minimum_normal_z, s_query_batch_result *results, long count);

/* Tests each body of one component against each body of the other.
   Returns true if any pair reports contacts. Writes the points with the least signed separation
   and their distance in world units. Moving point_b along the contact normal by that distance
   gives point_a. The normal is not returned.
   Returns false without writing for NONE or a component outside the world.
   If no pair reports a point, returns false with distance set to FLT_MAX. */
bool __stdcall physlib_components_find_closest_points(
	long component_a, long component_b, point3f *point_a, point3f *point_b, real *distance);

#endif
