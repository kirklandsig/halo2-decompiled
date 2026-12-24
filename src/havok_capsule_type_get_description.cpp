// @flags /O2 /GL-
// Havok (third-party physics library): copying an object's description out,
// as a free function.

struct s_havok_capsule_values;

class c_havok_capsule_source_view
{
public:
	void havok_capsule_get_description(s_havok_capsule_values *out) const;
};

// Copies the description of a capsule out, as an operation of its type descriptor.
// @retail 0x2df2f0
void __cdecl havok_capsule_type_get_description(c_havok_capsule_source_view const *object, s_havok_capsule_values *out)
{
	object->havok_capsule_get_description(out);
}
