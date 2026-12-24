// @flags /O2 /GL-
// Havok (third-party physics library): setting an object from a description,
// as a free function.

struct s_havok_sweep_settings
{
	long field_0;
	char field_4[4];
	long field_8;
	float field_c;
	float field_10;
};

class c_havok_swept_shape
{
public:
	char field_0[0x20];
	float field_20;
	float field_24;
	float field_28;
	float field_2c;

	void havok_swept_shape_set_settings(s_havok_sweep_settings const *arg_0);
};

// Sets a swept shape from a settings record, as a callback of its type descriptor.
// @retail 0x2dc0d0
void __cdecl havok_swept_shape_apply_settings(c_havok_swept_shape *object, s_havok_sweep_settings const *description)
{
	object->havok_swept_shape_set_settings(description);
}
