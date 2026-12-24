// @flags /O2 /GL-
// Havok (third-party physics library): keeping the child objects for a pair
// of shapes given the other way round.

struct s_havok_shape_list_side;
struct s_havok_shape_list_other_shape;
struct s_havok_shape_list_query_input;

class c_havok_shape_list_agent
{
public:
	void havok_shape_list_agent_update_filter(s_havok_shape_list_side const *description, s_havok_shape_list_other_shape **other, s_havok_shape_list_query_input const *context);
	void havok_shape_list_agent_update_filter_swapped(s_havok_shape_list_other_shape **other, s_havok_shape_list_side const *description, s_havok_shape_list_query_input const *context);
};

// Passes on a filter update when the shape list is the second shape.
// @retail 0x2edff0
void c_havok_shape_list_agent::havok_shape_list_agent_update_filter_swapped(s_havok_shape_list_other_shape **other, s_havok_shape_list_side const *description, s_havok_shape_list_query_input const *context)
{
	havok_shape_list_agent_update_filter(description, other, context);
}
