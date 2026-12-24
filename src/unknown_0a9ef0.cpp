#include "unknown_11c920.h"
#include "globals.h"

// @flags /O2 /arch:SSE /Gr

bool function_aa970(long index);
transform4x3f *function_ba160(long index, transform4x3f *matrix);
void function_ba1d0(long index, vector3f *linear, vector3f *angular);
void function_aaca0(long index, point3f const *position, vector3f const *forward, vector3f const *up,
	vector3f const *linear, vector3f const *angular, vector3f *linear_result, vector3f *angular_result);
void function_aa9e0(long index, point3f const *previous_position, vector3f const *velocity);
void __stdcall function_b77d0(long index, vector3f const *linear, vector3f const *angular);
void function_aab40(long index, point3f const *position, vector3f const *forward,
	vector3f const *up, vector3f const *linear, vector3f const *angular);

// Keep this draft disabled: its matrix-query caller changes 0xba160's
// nested 0x1420f0 convention and loses the existing 0xba160 match.
point3f *function_b9dd0(long index, point3f *result);
bool function_1c5210(transform4x3f const *matrix, void *shape, long excluded_component, long filter);

class c_part;
struct s_pair_element;
struct s_single_element;
struct s_part_table
{
	byte unknown00[0x20];
	long pair_a_count;
	s_pair_element *pairs_a;
	long single_count;
	s_single_element *singles;
	long pair_b_count;
	s_pair_element *pairs_b;
	void construct_shapes();
	c_part *get_shape(long index);
};

class c_z_shape_view
{
public:
	virtual void v0() = 0;
	virtual void v1() = 0;
	virtual void v2() = 0;
	virtual void v3() = 0;
	virtual void v4() = 0;
	virtual long v5() = 0;
};

#include "unknown_0a9f20.h"

extern real g_47f05c;



// The selection result must be supplied by the caller in addition to mode.
// @retail 0xaa260
void function_aa260(long selection, long object_index, vector3f const *linear, long mode,
	point3f const *position, vector3f const *forward, vector3f const *up, vector3f const *angular)
{
	switch (selection)
	{
	case 1:
		function_aab40(object_index, position, forward, up, linear, angular);
		break;
	case 2:
		{
			bool change_linear = linear != NULL;
			bool change_angular = angular != NULL;
			if (!function_aa970(object_index) && (change_linear || change_angular))
			{
				transform4x3f current;
				function_ba160(object_index, &current);
				point3f local_010335 = position ? *position : current.position;
				vector3f local_de61cc = forward ? *forward : current.forward;
				vector3f local_523673 = up ? *up : current.up;
				vector3f desired_linear, desired_angular;
				function_ba1d0(object_index, &desired_linear, &desired_angular);
				if (change_linear)
				{
					vector3f difference;
					difference.i = linear->i - desired_linear.i;
					difference.j = linear->j - desired_linear.j;
					difference.k = linear->k - desired_linear.k;
					if (mode == 2 && !(difference.j * difference.j +
						(difference.i * difference.i + difference.k * difference.k) > 0.06f))
						change_linear = false;
					else desired_linear = *linear;
				}
				if (change_angular)
				{
					vector3f difference;
					difference.i = angular->i - desired_angular.i;
					difference.j = angular->j - desired_angular.j;
					difference.k = angular->k - desired_angular.k;
					if (mode == 2 && !(difference.k * difference.k + difference.j * difference.j +
						difference.i * difference.i > 0.01f))
						change_angular = false;
					else desired_angular = *angular;
				}
				vector3f adjusted_linear, adjusted_angular;
				function_aaca0(object_index, &local_010335, &local_de61cc, &local_523673,
					&desired_linear, &desired_angular, &adjusted_linear, &adjusted_angular);
				if (!change_linear && !change_angular)
					return;
				if (change_linear)
					function_aa9e0(object_index, NULL, &adjusted_linear);
				function_b77d0(object_index, change_linear ? &adjusted_linear : NULL,
					change_angular ? &adjusted_angular : NULL);
			}
		}
		break;
	}
}



bool function_a76b0(long object_index, long flag);
struct s_location;
void function_a96d0(long object_index, vector3f const *position);
void function_a9770(long object_index, vector3f const *up, vector3f const *forward);
void function_a9640(long object_index);
void function_b75a0(long object_index, point3f const *position, vector3f const *forward,
    vector3f const *up, s_location const *location, bool unknown);

// @retail 0xaab40
void function_aab40(long object_index, point3f const *position, vector3f const *forward,
    vector3f const *up, vector3f const *linear, vector3f const *angular)
{
    bool update = true;
    byte *object = *(byte **)(g_4e0300->data + (object_index & 0xffff) * 12 + 8);
    if (position)
    {
        bool type_zero = g_4e0300->data[(object_index & 0xffff) * 12 + 3] == 0;
        vector3f delta;
        vector3d_from_points3d((point3f *)(object + 0x64), position, &delta);
        bool moved = (real)(delta.j * delta.j) + (real)(delta.k * delta.k) +
            (real)(delta.i * delta.i) > 1.0f;
        bool parent = *(long *)(object + 0x14) != NONE;
        bool flag = function_a76b0(object_index, false);
        update = !moved && !parent && !flag && type_zero;
    }
    function_aa9e0(object_index, position, linear);
    if (update)
    {
        if (position)
        {
            byte *current = *(byte **)(g_4e0300->data + (object_index & 0xffff) * 12 + 8);
            function_a96d0(object_index, (vector3f *)(current + 0x64));
        }
        if (forward && up)
        {
            byte *current = *(byte **)(g_4e0300->data + (object_index & 0xffff) * 12 + 8);
            function_a9770(object_index, (vector3f *)(current + 0x70), (vector3f *)(current + 0x7c));
        }
    }
    else function_a9640(object_index);
    function_b75a0(object_index, position, forward, up, NULL, false);
    function_b77d0(object_index, linear, angular);
}
