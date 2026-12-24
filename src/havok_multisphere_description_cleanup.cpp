// @flags /O2 /GL-
// The physics type system calls this function when it discards a sphere set description.
// The array releases its storage only if the description owns it.

class c_havok_multisphere_array_owner
{
public:
	long field_0;
	void *data;
	long size;
	unsigned long capacity;

	void release();
};

// @retail 0x2fc640
void __cdecl havok_multisphere_type_release_description(c_havok_multisphere_array_owner *array)
{
	array->release();
}
