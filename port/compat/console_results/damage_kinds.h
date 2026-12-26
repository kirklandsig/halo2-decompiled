/* Check all 256 combinations of six damage kind bits and two flags. The console copies the whole byte
   even where the field is declared bool. Unoptimised clang can copy only the low bit. */

static int port_wrong, port_kind_8, port_kind_3;

/* Compare the original byte with the one received. Keep two examples for the failure report. */
static void port_arrived(int kind, int arrived)
{
	port_wrong += arrived != kind;
	if (kind == 8)
	{
		port_kind_8 = arrived;
	}
	if (kind == 3)
	{
		port_kind_3 = arrived;
	}
}

static void port_check_kinds(char const *what)
{
	printf("a kind of 8 arrives as %d, a kind of 3 as %d; %d of 256 wrong\n", port_kind_8, port_kind_3, port_wrong);
	port_check(!port_wrong && port_kind_8 == 8 && port_kind_3 == 3, what);
}
