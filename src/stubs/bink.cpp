// The movie player and its shutdown callback call the Bink library.
// Compile these stubs without link-time optimization to keep the library's calling conventions.

// @stub 0x3e2820
int __stdcall BinkSetMemory(void *(__stdcall *allocate)(unsigned long), void (__stdcall *free)(void *))
{
	return 0;
}

// @stub 0x3e2330
int __stdcall function_3e2330(void *movie) { return 0; }
// @stub 0x3e2870
int __stdcall function_3e2870(void *movie) { return 0; }
// @stub 0x3e2e50
void __stdcall function_3e2e50(void *movie) { }
// @stub 0x3e2830
int __stdcall function_3e2830(void *movie, void *destination, long pitch, long height, long x, long y, unsigned long flags) { return 0; }
// @stub 0x3e0450
void __stdcall function_3e0450(void *open, void *direct_sound) { }
// @stub 0x3e0af0
void *__stdcall function_3e0af0(char const *name, unsigned long flags) { return 0; }
// @stub 0x3e2630
int __stdcall function_3e2630(void *movie, unsigned long track, unsigned long *bins, unsigned long count) { return 0; }
// @stub 0x3e2680
int __stdcall function_3e2680(void *movie, unsigned long track, unsigned long *bins, long *volumes, unsigned long count) { return 0; }
// @stub 0x3e3c90
void *__stdcall function_3e3c90(void *a) { return 0; }
// @stub 0x3e2ff0
void __stdcall function_3e2ff0(void *p) { }
