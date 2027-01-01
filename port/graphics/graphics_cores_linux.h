/* The Android app checks for fast cores even when the system chooses
   where to run. When sampling, it counts pictures finished on fast cores. */
#ifdef PORT_ANDROID_APP
enum { sample_by_default = 1 };
#else
enum { sample_by_default = 0 };
#endif

static void port_cores_select(int requested)
{
	if (requested || sample_by_default)
		choose_cores("/sys/devices/system/cpu", "/proc/cpuinfo", requested);
}
