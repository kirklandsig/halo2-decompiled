/* Hosts without Linux CPU affinity leave the choice to the system. */
void port_cores_second(void) {}
void port_cores_picture(int second) { (void)second; }
int port_cores_before_create(void) { return 0; }
void port_cores_after_create(int restore) { (void)restore; }

static void port_cores_select(int requested)
{
	if (requested)
		port_graphics_note("graphics: fast cores cannot be selected on this system.");
}
