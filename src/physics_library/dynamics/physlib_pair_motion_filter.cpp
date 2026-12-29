// @flags /O2 /GL-
// The world's default pair filter selects pairs eligible for a search for a time within the step
// when their contacts meet the separation tolerance. A result of 1 selects the pair.
// The filter checks whether either body is fixed or follows keyframed motion.
#include "world_pair_filter.h"
#include "physlib_motion_kinds.h"

// The filter asks only for the kind of motion (e_physlib_motion_kind).
// Slots 1 through 5 stand for integrate, apply_accumulated, write_state, read_state
// and output_size in the virtual table of c_motion_dispatch.
class c_physlib_filter_motion_source
{
public:
	virtual ~c_physlib_filter_motion_source();
	virtual void integrate_slot() = 0;
	virtual void apply_accumulated_slot() = 0;
	virtual void write_state_slot() = 0;
	virtual void read_state_slot() = 0;
	virtual void output_size_slot() = 0;
	virtual long kind() = 0;
};

struct s_physlib_pair_filter_entity
{
	char unknown0[0x3c];
	c_physlib_filter_motion_source *motion_state;
	unsigned char fixed; // The body never moves, as in s_physlib_pair_owner_entity.
};

struct s_physlib_pair_filter_collidable
{
	char unknown0[0x20];
	s_physlib_pair_filter_entity const *owner;
};

// Returns 1 if either body is fixed or keyframed and 0 otherwise.
// A keyframed body can move, but it follows a given path and forces do not change its motion.
// @retail 0x319230
s_physlib_pair_filter_result c_physlib_pair_motion_filter::physlib_pair_has_fixed_or_keyframed_body(
	s_physlib_pair_filter_collidable const *first_collidable,
	s_physlib_pair_filter_collidable const *second_collidable) const
{
	s_physlib_pair_filter_entity const *first = first_collidable->owner;
	// The extra references match the original's code.
	s_physlib_pair_filter_entity const *&first_owner = first;
	s_physlib_pair_filter_entity const *second = second_collidable->owner;
	unsigned char first_fixed = first_owner->fixed;
	unsigned char &first_fixed_ref = first_fixed;
	if (first_fixed_ref || second->fixed)
	{
		return s_physlib_pair_filter_result(1);
	}
	if (first_owner->motion_state->kind() == _physlib_motion_kind_keyframed ||
		second->motion_state->kind() == _physlib_motion_kind_keyframed)
	{
		return s_physlib_pair_filter_result(1);
	}
	return s_physlib_pair_filter_result(0);
}
