// @flags /O2 /GL-
// When the shape list comes second, the agent swaps the bodies so the filter can
// check each child against the other shape.

struct s_havok_shape_list_side;
struct s_havok_shape_list_other_shape;
struct s_havok_shape_list_query_input;

class c_havok_shape_list_agent
{
public:
	void havok_shape_list_agent_update_filter(s_havok_shape_list_side const *description, s_havok_shape_list_other_shape **other, s_havok_shape_list_query_input const *context);
	void havok_shape_list_agent_update_filter_swapped(s_havok_shape_list_other_shape **other, s_havok_shape_list_side const *description, s_havok_shape_list_query_input const *context);
};

// @retail 0x2edff0
void c_havok_shape_list_agent::havok_shape_list_agent_update_filter_swapped(
	s_havok_shape_list_other_shape **other, s_havok_shape_list_side const *description,
	s_havok_shape_list_query_input const *context)
{
	havok_shape_list_agent_update_filter(description, other, context);
}
