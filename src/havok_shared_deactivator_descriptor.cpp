// @flags /O2 /GL-

unsigned char g_480c38[40];

// Returns the type descriptor used to construct the deactivator that rejects both sleep tests.
// @retail 0x31c4a0
void *__cdecl havok_shared_deactivator_get_class()
{
	return g_480c38;
}
