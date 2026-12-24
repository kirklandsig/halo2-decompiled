// @flags /O2 /GL-
// Havok (third-party physics library): copying an object's description out,
// as a free function.

struct s_havok_box_description;

class c_havok_box_description_source
{
public:
	void havok_box_export_description(s_havok_box_description *out) const;
};

// Copies the user value, radius and half extents of a box into its description.
// @retail 0x2fe240
void __cdecl havok_box_type_get_description(c_havok_box_description_source const *object, s_havok_box_description *out)
{
	object->havok_box_export_description(out);
}
