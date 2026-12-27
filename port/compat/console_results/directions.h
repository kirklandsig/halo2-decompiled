/* Provides the angles, console results and comparison used by the tests of directions from yaw and pitch.
   The console keeps the sines and cosines unrounded until it stores the horizontal components. */

/* Each row holds yaw, pitch and the console's x, y and z components as float bits. */
static unsigned long const port_aims[][5] =
{
	{ 0xbf42ec2e, 0xbf8566ae, 0x3ebae939, 0xbeb22787, 0xbf5d0f3e },
	{ 0x3f3ac526, 0xbf78672f, 0x3ed7a8b4, 0x3ec0d493, 0xbf5337ba },
	{ 0x3fd7da92, 0xbd15fdf7, 0xbdebfc2c, 0x3f7e1f3f, 0xbd15f562 },
	{ 0xbf280c2b, 0x3f156226, 0x3f293cf9, 0xbf0261f7, 0x3f0d0c85 },
	{ 0x3dae123e, 0xbf6cdaeb, 0x3f197837, 0x3d513653, 0xbf4c7ae8 },
	{ 0xbf28fbfe, 0x3e25811d, 0x3f479668, 0xbf1aee68, 0x3e24c8e3 }
};

/* Checks each direction computed by direct against the console's.
   direct reads yaw and pitch from given and writes all three direction components to out. */
static void port_check_directions(void (*direct)(vector3f *out, real const *given),
	char const *what = "a direction from two angles")
{
	int const rows = NUMBEROF(port_aims);
	int wrong = 0;

	for (int i = 0; i < rows; i++)
	{
		vector3f direction;
		direct(&direction, (real const *)port_aims[i]);
		wrong += memcmp(&direction, &port_aims[i][2], sizeof(direction)) != 0;
	}
	printf("%d of %d directions otherwise than the console's\n", wrong, rows);
	port_check(!wrong, what);
}
