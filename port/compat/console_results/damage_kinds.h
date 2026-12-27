/* Supplies the damage_kind_*.cpp tests with a shared check that every damage kind and modifier combination survives.
   The console copies the whole byte even where the field is declared bool. Unoptimized clang can copy only
   the low bit. */

static int port_wrong, port_kind_8, port_kind_3;

/* Compare the original byte with the one received. Keep two examples to print with the error count.
   If only the low bit survives, 8 becomes 0 and 3 becomes 1. */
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
