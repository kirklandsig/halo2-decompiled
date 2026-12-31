/* Reserve the image wherever the running app has room below 4 GB.
   port_unload needs to know when the reservation succeeded. */
static void find_place(void)
{
	uintptr_t at = port_find_space(limit - base, port_reserve_exact);
	if (!at)
	{
		char line[3700] = "no low address range for the image";
		port_low_map_text(line + strlen(line), sizeof(line) - strlen(line));
		fail(line);
	}
	slide = at - base;
	mapped = 1;
}
