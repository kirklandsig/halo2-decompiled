/* Try the linked address first, then move up by 1 MB at a time.
   Leave the range starting at FIRST_ALLOC for the game's heap. */
static void find_place(void)
{
	if (getenv("HALO2_PORT_TEST_OCCUPY") && !port_reserve_exact(base, IMAGE_PAGE_SIZE))
		fail("cannot occupy the first page for the test");
	while (!port_reserve_exact(base + slide, limit - base))
	{
		slide += 0x100000;
		if (limit + slide > FIRST_ALLOC)
			fail("no low address range for the image");
	}
}
