// Empty stand-ins for the functions of the Bink library, which plays the movies. The library itself is not part of
// this source. The movie player (movie_player.cpp), its startup (bink_initialization.cpp) and its shutdown callback
// (game_state_module_callbacks.cpp) call them. Here they do nothing and return zero.
// They are compiled without link-time optimization, which keeps the library's calling conventions.

// @stub 0x3e2820
int __stdcall BinkSetMemory(void *(__stdcall *allocate)(unsigned long), void (__stdcall *free)(void *))
{
	return 0;
}

// @stub 0x3e2330
int __stdcall bink_is_frame_pending(void *movie) { return 0; }
// @stub 0x3e2870
int __stdcall bink_decode_current_frame(void *movie) { return 0; }
// @stub 0x3e2e50
void __stdcall bink_advance_movie_frame(void *movie) { }
// @stub 0x3e2830
int __stdcall bink_copy_decoded_frame(void *movie, void *destination, long pitch, long height, long x, long y, unsigned long flags) { return 0; }
// @stub 0x3e0450
void __stdcall bink_register_sound_opener(void *open, void *direct_sound) { }
// @stub 0x3e0af0
void *__stdcall bink_open_movie(char const *name, unsigned long flags) { return 0; }
// @stub 0x3e2630
int __stdcall bink_track_set_mix_bins(void *movie, unsigned long track, unsigned long *bins, unsigned long count) { return 0; }
// @stub 0x3e2680
int __stdcall bink_track_set_bin_volumes(void *movie, unsigned long track, unsigned long *bins, long *volumes, unsigned long count) { return 0; }
// @stub 0x3e3c90
void *__stdcall bink_on_direct_sound_open(void *direct_sound) { return 0; }
// @stub 0x3e2ff0
void __stdcall bink_close_decoder(void *movie) { }
