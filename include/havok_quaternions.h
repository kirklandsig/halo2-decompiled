/* Quaternion operations for rigid bodies: normalize, multiply, find the rotation between two
   orientations, rotate a vector and convert a rotation matrix.
   Rigid bodies keep their orientation as a quaternion with the scalar part last.
   The quaternion types here are views of the same four floats. Each declares the operations of one
   source file, and callers cast between them. */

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

/* The view for the quaternion product. components holds the vector part in the first three lanes and the
   scalar part in the last.
   The integrator multiplies half the angular velocity quaternion by the current orientation. */
class c_havok_rotation_quaternion
{
public:
	__m128 components;

	/* Stores the quaternion product left * right here. The result turns by right first, then by left.
	   The destination must be separate from both inputs. */
	void havok_quaternion_multiply(
		c_havok_rotation_quaternion const &left, c_havok_rotation_quaternion const &right);
};

/* An orientation, the rotation between two orientations or an axis from havok_quaternion_get_axis. */
struct s_havok_quaternion
{
	__m128 v; /* All four components, the scalar part last. */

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

/* The orientation of a component's body. The game asks for the quaternion of a rotation matrix here. */
class c_component_rotation
{
public:
	hkVector4 value;
	/* Stores the quaternion of the rotation matrix in value. */
	void set(hkRotation const &rotation);
};

#endif
