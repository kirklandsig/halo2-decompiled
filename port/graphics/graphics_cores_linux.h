/* Android also records which cores drew each picture when the
   game leaves the choice of cores to the system. */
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
