// @flags /O2 /GL-
// Havok (third-party physics library): copying an object's table of 32
// masks out and back in, as free functions.

struct s_havok_mask_filter_settings
{
	long field_0;
	unsigned long masks[32];
};

class c_havok_mask_filter_view
{
public:
	char unknown0[0x18];
	long field_18;
	unsigned long masks[32];

	void get(s_havok_mask_filter_settings *out) const;
	void set(const s_havok_mask_filter_settings *in);
};

// Copies the filter setting and its 32 collision masks into a description.
// @retail 0x2fbaa0
void __cdecl havok_mask_filter_export_settings(c_havok_mask_filter_view const *object, s_havok_mask_filter_settings *out)
{
	object->get(out);
}

// Updates the filter setting and all 32 collision masks from a description.
// @retail 0x2fbab0
void __cdecl havok_mask_filter_apply_settings(c_havok_mask_filter_view *object, const s_havok_mask_filter_settings *in)
{
	object->set(in);
}
