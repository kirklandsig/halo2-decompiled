// @flags /O2 /GL-
// Havok (third-party physics library): copies an object's word and vectors
// out through its own method.

struct s_havok_multisphere_description;

class c_havok_multisphere_source
{
public:
	void havok_multisphere_export_description(s_havok_multisphere_description *out) const;
};

// Copies the user value and appends the sphere vectors to the description of a sphere set.
// @retail 0x2fc530
void __cdecl havok_multisphere_type_get_description(c_havok_multisphere_source const *object, s_havok_multisphere_description *out)
{
	object->havok_multisphere_export_description(out);
}
