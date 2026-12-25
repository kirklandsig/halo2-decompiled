/* port/compat/console_results/directions.h: a direction made from two angles. The game writes these few lines out
   in nine places; each has a test, and the sines and cosines of all of them have to stay unrounded until the
   source line stores the product. */

/* the two angles, and the direction the console gives */
static unsigned long const port_aims[][5] =
{
	{ 0xbf42ec2e, 0xbf8566ae, 0x3ebae939, 0xbeb22787, 0xbf5d0f3e },
	{ 0x3f3ac526, 0xbf78672f, 0x3ed7a8b4, 0x3ec0d493, 0xbf5337ba },
	{ 0x3fd7da92, 0xbd15fdf7, 0xbdebfc2c, 0x3f7e1f3f, 0xbd15f562 },
	{ 0xbf280c2b, 0x3f156226, 0x3f293cf9, 0xbf0261f7, 0x3f0d0c85 },
	{ 0x3dae123e, 0xbf6cdaeb, 0x3f197837, 0x3d513653, 0xbf4c7ae8 },
	{ 0xbf28fbfe, 0x3e25811d, 0x3f479668, 0xbf1aee68, 0x3e24c8e3 }
};

/* direct: the place's own function, from the two angles at given */
static void port_check_directions(void (*direct)(vector3f *out, real const *given))
{
	int wrong = 0;

	for (int i = 0; i < 6; i++)
	{
		vector3f direction;
		direct(&direction, (real const *)port_aims[i]);
		wrong += memcmp(&direction, &port_aims[i][2], 12) != 0;
	}
	printf("%d of 6 directions otherwise than the console's\n", wrong);
	port_check(!wrong, "a direction from two angles");
}
