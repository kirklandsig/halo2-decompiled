/* Supplies the body_step_*.cpp tests with cases and a shared check of a rigid body's sweep distance in one step.
   The sweep distance is the sweep radius times the angular speed times the length of the step. It estimates
   how far the body travels due to its rotation.
   The distance is stored in the fourth component alongside the previous center. */

static real const port_seconds_per_step = 1.0f / 30.0f;
unsigned long const g_physlib_motion_xyz_mask[4] = { 0xffffffff, 0xffffffff, 0xffffffff, 0 };

/* The sweep calculation needs no rotation result. */
void c_physlib_rotation_quaternion::physlib_quaternion_multiply(c_physlib_rotation_quaternion const &,
	c_physlib_rotation_quaternion const &)
{
	components = _mm_setzero_ps();
}
void s_physlib_rotation_quaternion::physlib_quaternion_normalize() {}
void s_physlib_motion_rotation_matrix::physlib_rotation_from_quaternion(__m128 const *) {}
void s_physlib_quaternion_rotated_vector::physlib_quaternion_rotate_vector(s_physlib_quaternion const &,
	s_physlib_quaternion_rotated_vector const &)
{
	v = _mm_setzero_ps();
}

/* Check the sweep distance after one step against the console's result for each row.
   Each row holds the sweep radius, three angular velocity components and the console's sweep distance.
   The supplied turn function advances the motion by 1/30 second at that angular velocity. */
template <class t_motion, int rows>
static void port_check_steps(unsigned long const (&steps)[rows][5],
	void (*turn)(t_motion *motion, unsigned long const *speed))
{
	alignas(t_motion) static byte room[sizeof(t_motion)];
	t_motion *motion = (t_motion *)room;
	int wrong = 0;

	for (int i = 0; i < rows; i++)
	{
		memset(room, 0, sizeof(room));
		memcpy(&motion->sweep_radius, &steps[i][0], sizeof(motion->sweep_radius));
		turn(motion, &steps[i][1]);
		wrong += memcmp(&motion->angular_sweep_distance, &steps[i][4], sizeof(motion->angular_sweep_distance)) != 0;
	}
	printf("%d of %d steps otherwise than the console's\n", wrong, rows);
	port_check(!wrong, "the length a rigid body turned in a step");
}

static unsigned long const port_steps[][5] =
{
	{ 0xbee4ece0, 0x3f0f5eea, 0x3eec14e0, 0xbe7ca928, 0xbc3b1ba7 },
	{ 0xbf44d128, 0x3e808da0, 0x3eadf6c8, 0xbdd245a0, 0xbc368d32 },
	{ 0xbeb8baf0, 0xbe339808, 0x3eef1dfc, 0x3ef996d4, 0xbc097089 },
	{ 0x3f42129e, 0xbf22d18c, 0x3e448d08, 0x3f03d80e, 0x3cae02ea },
	{ 0xbec6b068, 0xbf2df6c0, 0x3f3fe120, 0x3e5ebf98, 0xbc5b51aa },
	{ 0x3f29919a, 0xbf530fd2, 0xbd603600, 0x3e142370, 0x3c97b97a }
};
