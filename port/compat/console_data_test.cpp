// port/compat/console_data_test.cpp: places where the game's source named the wrong piece of the console's data, or left a
// piece out, and the port has a part of its own (#if GAME_BUILD) that has it right. Each is compiled from the game's own
// file. console_data_test.py builds it once for each value of PORT_DATA_TEST and each build level, and runs it.
//   1  how far into its data a sound has played, for a stream that starts again (src/unknown_218ac0.cpp)
//   2  the physics library's services that start-up links into one list (src/unknown_2d7540.cpp)

#if PORT_DATA_TEST == 1
#include "../../src/unknown_218ac0.cpp"
#else
#include "../../src/unknown_2d7540.cpp"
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
					bytes = sound_format_duration_to_bytes(format, type, rate, durations[i]);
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
c_reference_name_registry *__cdecl function_2d73a0() { return (c_reference_name_registry *)port_make(1); }
class_2da270 *__cdecl function_2d7f40() { return (class_2da270 *)port_make(2); }
scratch_owner_2d88a0 *__cdecl function_2d8990() { return (scratch_owner_2d88a0 *)port_make(3); }
empty_2da2a0 *__cdecl function_2da2a0() { return (empty_2da2a0 *)port_make(4); }
array_owner_2dc150 *__cdecl function_2dc150() { return (array_owner_2dc150 *)port_make(5); }
c_sized_reference_a9ef0 *__cdecl function_3724b0() { return (c_sized_reference_a9ef0 *)port_make(6); }
class pointer_storage_372680;
pointer_storage_372680 *__cdecl allocate_pointer_storage_3726f0() { return (pointer_storage_372680 *)port_make(7); }
record_storage_372800 *__cdecl allocate_record_storage_372790() { return (record_storage_372800 *)port_make(8); }
c_reference_name_registry *g_48011c;
bootstrap_service_2d8780 *g_480148;
scratch_31c100 *g_484b38;

/* Start-up puts each service in front of the ones before it: the console's list goes from the last to the first. */
static void port_test(void)
{
	int count = 0, right = 1;

	for (lane_a_registration *entry = g_480174; entry; entry = entry->next)
		count++;
	printf("%d services in the list\n", count);
	port_check(count == 8, "start-up links the console's eight services");
	initialize_registered_services_2d7ca0();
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
