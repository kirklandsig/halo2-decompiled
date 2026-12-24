// @flags /O2 /GL-
// Havok (third-party physics library): an array of 16-byte entries giving
// its storage back, as a free function.

class c_havok_multisphere_array_owner
{
public:
	long field_0;
	void *data;
	long size;
	unsigned long capacity;

	void release();
};

// Releases owned sphere vectors when the sphere set description is discarded.
// @retail 0x2fc640
void __cdecl havok_multisphere_type_release_description(c_havok_multisphere_array_owner *array)
{
	array->release();
}
