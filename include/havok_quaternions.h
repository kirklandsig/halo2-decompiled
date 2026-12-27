/* Rigid bodies keep their orientation as a quaternion with the scalar part last. */

#ifndef HAVOK_QUATERNIONS_H
#define HAVOK_QUATERNIONS_H

#include <xmmintrin.h>
#include "havok_components.h"

/* Normalization scales all four components in place to give the quaternion
   unit length. The input must be nonzero. */
struct s_havok_rotation_quaternion
{
	__m128 components;
	void havok_quaternion_normalize();
};

/* The integrator multiplies half the angular velocity quaternion by the current orientation. */
class c_havok_rotation_quaternion
{
public:
	__m128 vector;

	/* Stores the quaternion product left * right here. The result turns by right first, then by left.
	   The destination must be separate from both inputs. */
	void havok_quaternion_multiply(
		c_havok_rotation_quaternion const &left, c_havok_rotation_quaternion const &right);
};

/* The rotation of the body. */
struct s_havok_quaternion
{
	__m128 v;

	/* Stores the rotation from current to target in this quaternion.
	   Both inputs must be unit quaternions. The destination must be separate from both inputs. */
	void havok_quaternion_get_difference(s_havok_quaternion const &target, s_havok_quaternion const &current);

	/* Stores the unit axis of the shorter rotation in the first three components of out.
	   The input's vector part must have nonzero length. Its inverse length scales all four
	   components, and a negative scalar reverses all four signs. */
	void havok_quaternion_get_axis(s_havok_quaternion &out) const;
};

/* The quaternion step uses this vector for the rotated offset of the center of mass. */
struct s_havok_quaternion_rotated_vector
{
	__m128 v;

	/* Rotates the input vector by the unit quaternion and stores the result here. */
	void havok_quaternion_rotate_vector(
		s_havok_quaternion const &rotation, s_havok_quaternion_rotated_vector const &vector);
};

/* The game asks for the quaternion of a rotation matrix here. */
class c_component_rotation
{
public:
	hkVector4 value;
	void set(hkRotation const &rotation);
};

#endif
