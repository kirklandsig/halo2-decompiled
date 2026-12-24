// @flags /O2 /GL-
// Havok (third-party physics library): a free function that copies an
// object's state out into a flat record (havok_world_get_description).

struct s_havok_world_collision_input;
struct s_havok_world_settings_snapshot;

class c_havok_world_settings_reader
{
public:
	s_havok_world_collision_input *link;
	void havok_world_get_description(s_havok_world_settings_snapshot *out) const;
};

// Fills a description with the current gravity, bounds, solver settings and other world options.
// @retail 0x3111a0
void __cdecl havok_world_export_settings(c_havok_world_settings_reader const *object, s_havok_world_settings_snapshot *out)
{
	object->havok_world_get_description(out);
}

class c_havok_world_settings_writer
{
public:
	void havok_world_apply_description(void const *record);
};

// Applies gravity and solver values from a description and updates the derived step factors.
// @retail 0x3111b0
void __cdecl havok_world_apply_settings(c_havok_world_settings_writer *object, void const *record)
{
	object->havok_world_apply_description(record);
}
