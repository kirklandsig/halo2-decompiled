// @flags /O2 /GL-
// Havok (third-party physics library): moving to the end of a range every
// active entry whose surface fails the ray test, shrinking the range by one
// each time.
#include <xmmintrin.h>

struct s_havok_welded_contact_answer
{
	char value;

	s_havok_welded_contact_answer(bool value_) : value((char)value_) {}
};

struct s_havok_welding_surface_ray
{
	__m128 start;
	__m128 direction;
};

struct s_havok_weld_limits;

// a vector copied as a whole
struct s_havok_weld_vector
{
	__m128 value;

	s_havok_weld_vector() {}
	s_havok_weld_vector(s_havok_weld_vector const &other) : value(other.value) {}

	void operator=(s_havok_weld_vector const &other)
	{
		value = other.value;
	}
};

struct s_havok_weld_surface
{
	s_havok_weld_vector point;
	s_havok_weld_vector direction;

	s_havok_weld_surface() {}
};

struct s_havok_weld_candidate
{
	s_havok_weld_vector field_0;
	s_havok_weld_vector field_10;
	float field_20;
	float field_24;
	s_havok_weld_vector field_30;
	s_havok_weld_vector field_40;
	s_havok_weld_surface surface;
	long field_70;
	long field_74;
	long field_78;
	char state;
	char field_7d;
};

struct s_havok_weld_range
{
	s_havok_weld_candidate *data;
};

class c_havok_contact_welding_test
{
public:
	s_havok_welded_contact_answer havok_weld_contact_is_visible(s_havok_welding_surface_ray const *ray, s_havok_weld_surface const *surface, s_havok_weld_limits const *limits);
	int havok_weld_cull_hidden_contacts(s_havok_welding_surface_ray const *ray, s_havok_weld_range *entries, int first, int end, s_havok_weld_limits const *limits);
};

// returns the range's new end
// @retail 0x2fa0d0
int c_havok_contact_welding_test::havok_weld_cull_hidden_contacts(s_havok_welding_surface_ray const *ray, s_havok_weld_range *entries, int first, int end, s_havok_weld_limits const *limits)
{
	for (int i = first; i < end;)
	{
		s_havok_weld_candidate *data = entries->data;
		if (data[i].state == 1 && !havok_weld_contact_is_visible(ray, &data[i].surface, limits).value)
		{
			s_havok_weld_candidate &last = data[end - 1];
			s_havok_weld_candidate &current = data[i];
			s_havok_weld_candidate kept(current);
			current = last;
			last = kept;
			end--;
		}
		else
		{
			i++;
		}
	}
	return end;
}
