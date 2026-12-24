// port/compat/console_data_test.cpp: places where the game's source named the wrong piece of the console's data, or left a
// piece out, and the port has a part of its own (#if GAME_BUILD) that has it right. Each is compiled from the game's own
// file. console_data_test.py builds it once for each value of PORT_DATA_TEST and each build level, and runs it.
//   1  how far into its data a sound has played, for a stream that starts again (src/sound_permutation_timing.cpp,
//      called by sound_voice_restart_stream in src/sound_playback.cpp)
//   2  the physics library's services that start-up links into one list (src/havok_service_registration.cpp)

#if PORT_DATA_TEST == 1
#include "../../src/sound_permutation_timing.cpp"
#else
#include "../../src/havok_service_registration.cpp"
#endif

extern "C" int __cdecl printf(char const *, ...);

static int port_failed;

static void port_check(bool right, char const *what)
{
	printf("%s: %s\n", right ? "ok" : "FAIL", what);
	port_failed += !right;
}

#if PORT_DATA_TEST == 1
/* A sound's format says how its samples are packed, its type how many channels it has: a whole block of each channel is
   the least that can be played. 0, 2 and 3 hold a sample in two bytes, 4 in one, and 1 packs 64 of them in 36 bytes. */
static void port_test(void)
{
	static long const block_samples[5] = { 1, 64, 1, 1, 1 }, block_bytes[5] = { 2, 36, 2, 2, 1 };
	static long const rates[3] = { 22050, 44100, 32000 }, channels[3] = { 1, 2, 1 };
	static real const durations[4] = { 0.0f, 0.3701f, 1.3017f, 7.9013f };
	int wrong = 0;

	for (long format = 0; format < 5; format++)
		for (long type = 0; type < 3; type++)
		{
			int here = 0;
			long bytes = 0, right = 0;

			for (long rate = 0; rate < 3; rate++)
				for (long i = 0; i < 4; i++)
				{
					double samples = (double)rates[rate] * durations[i];

					right = (long)(samples / block_samples[format]) * block_bytes[format] * channels[type];
					/* (as sound_voice_restart_stream hands them over in the port) */
					bytes = sound_format_duration_to_bytes(type, format, rate, durations[i]);
					here += bytes != right;
				}
			if (here)
				printf("format %d, type %d: %d of 12 wrong; 7.9 seconds at the last rate end at byte %d, not %d\n",
					(int)format, (int)type, here, (int)bytes, (int)right);
			wrong += here;
		}
	port_check(!wrong, "a sound goes on at the byte it had played to, for each format, type and rate");
}

#else
/* the services, made up: each remembers that it was made */
static int port_made;
static int port_order[16];
static long port_service[16][8];

static void *port_make(int number)
{
	port_order[port_made++] = number;
	return port_service[number];
}
c_reference_name_registry *__cdecl havok_object_name_registry_create() { return (c_reference_name_registry *)port_make(1); }
c_havok_startup_hook *__cdecl havok_startup_hook_create() { return (c_havok_startup_hook *)port_make(2); }
c_havok_timing_buffer_owner *__cdecl havok_timing_buffer_owner_create() { return (c_havok_timing_buffer_owner *)port_make(3); }
c_havok_processor_clock *__cdecl havok_processor_clock_create() { return (c_havok_processor_clock *)port_make(4); }
c_havok_array_service *__cdecl havok_array_service_make() { return (c_havok_array_service *)port_make(5); }
c_sized_reference_base *__cdecl havok_solver_workspace_create() { return (c_sized_reference_base *)port_make(6); }
class c_havok_pointer_array_service;
c_havok_pointer_array_service *__cdecl havok_pointer_array_service_create() { return (c_havok_pointer_array_service *)port_make(7); }
c_havok_text_record_service *__cdecl havok_text_record_service_create() { return (c_havok_text_record_service *)port_make(8); }
c_reference_name_registry *g_havok_object_name_registry;
c_havok_startup_service *g_havok_startup_service;
s_havok_solver_scratch_buffer *g_484b38;

/* Start-up puts each service in front of the ones before it: the console's list goes from the last to the first. */
static void port_test(void)
{
	int count = 0, right = 1;

	for (s_havok_registration *entry = g_havok_service_registrations; entry; entry = entry->next)
		count++;
	printf("%d services in the list\n", count);
	port_check(count == 8, "start-up links the console's eight services");
	havok_registered_services_create();
	printf("made in this order:");
	for (int i = 0; i < port_made; i++)
	{
		printf(" %d", port_order[i]);
		right &= port_order[i] == 8 - i;
	}
	printf("\n");
	port_check(right && port_made == 8, "and each is made once, in the console's order");
}
#endif

extern "C" int __cdecl main(void)
{
	port_test();
	return port_failed != 0;
}
