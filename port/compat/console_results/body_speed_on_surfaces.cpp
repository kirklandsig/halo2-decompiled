// Checks the velocity a body gets from moving surfaces. The console adds each unrounded speed to the running
// sum, then rounds the sum. It compares the lengths of the summed normals and velocities with 0.0001
// before rounding either length.

#include "../../../src/physics/physlib_components.cpp"
#include <string.h>
#include "check.h"

/* Supply the default vectors, surfaces and material velocities. Record changes to the body's properties. */
static vector3f port_zero, port_up = { 0.0f, 0.0f, 1.0f };
vector3f *g_real_math_zero_vector3d = &port_zero;
vector3f *g_real_math_up3d = &port_up;
static s_bsp3d port_mesh;
s_bsp3d *g_structure_collision_bsp = &port_mesh;
/* Material zero has no velocity. The other slots hold materials 1 through 3. */
static vector3f port_speed[k_conveyor_material_limit + 1];
static long port_property_nonzero, port_property_writes, port_property_erases;

bool structure_get_surface_velocity(long index, vector3f *result)
{
	if (!index)
		return false;
	*result = port_speed[index];
	return true;
}

s_physlib_property_word c_physlib_entity_view::entity_property_erase(dword key)
{
	port_property_erases++;
	return s_physlib_property_word(0);
}

void c_physlib_entity_view::entity_property_put(dword key, s_physlib_property_word value)
{
	port_property_writes++;
	port_property_nonzero = value.m_data != 0;
}

/* Each row has 16 input floats and four console results. Each result has three velocity components
   and one word for the velocity mode and property changes. The last input selects the first case.
   The other three cases use three, two and one moving materials respectively. The case with two
   sets ignores_surface_velocity to disable pushes. The test still checks the computed velocity. */
static unsigned long const port_bodies[][32] =
{
	{ 0x3f8f9001, 0x3ee5d82e, 0x3ef7893d, 0x3e881e1e, 0xbfee2d95, 0x3f7ddd5c, 0x3fae623f, 0x3ee7153e,
	  0x3e79e5ae, 0xbe7c3058, 0x3e3c4397, 0xbe51187c, 0xbe8308ed, 0x40df8ac0, 0xbfff37e4, 0x3e2cab77,
	  0xbf736705, 0xc03b332f, 0x4045497b, 0x00010002, 0xbecf0733, 0xc0841ac4, 0x3fd66a9a, 0x00010101,
	  0xbec2b8d1, 0xbf95c28c, 0x3f9dd463, 0x00010002, 0xbf1d9e37, 0xc09f82ee, 0x3f2a25a5, 0x00010002 },
	{ 0xbe25a00f, 0xbe1656ad, 0xbf838c54, 0xc01da636, 0xc0d0df57, 0xbec1cbaf, 0xbf9f684b, 0xbe1b406b,
	  0xc0116fa4, 0xbe3588fe, 0xbfc6ab17, 0xc02c493d, 0x3e3e7196, 0xbeaf983b, 0x40e32f57, 0x40c3944c,
	  0x3c469f8d, 0x411b0417, 0xc0a55fb3, 0x00010002, 0x41473658, 0x3f5d8fcf, 0xc0fcf564, 0x00010002,
	  0x3b9ee60b, 0x4078068c, 0xc0044c90, 0x00010002, 0xbee2eb3c, 0x418dfd96, 0xc0c50fc2, 0x00010002 },
	{ 0x40610253, 0xbf96d3e5, 0x3e3284a1, 0xc0170eb7, 0x40210a2b, 0xc00e6ff7, 0x3e9dea27, 0xc08638fc,
	  0xc09f7509, 0x3fe33657, 0x3e95e883, 0x3f4ad3dd, 0xbed5a38b, 0x406f70a3, 0xbeaa9a54, 0x3e97f2fc,
	  0x4004bc1c, 0x3fa1322a, 0xbeb19c2f, 0x00010002, 0x40a5eb23, 0x40497eb3, 0xbf5e033a, 0x00010002,
	  0x3f802fd6, 0xbf8eb2db, 0xbfc1b49f, 0x00010002, 0x408e01f6, 0xbf5540e9, 0xc0bcd265, 0x00010002 },
	{ 0xbf6fe96c, 0xbfd96afb, 0xbfab35bc, 0xbf38b91f, 0x3fbef469, 0xc03b09d2, 0xbff0dea7, 0x3ed65068,
	  0x3ef0c6ea, 0xbf1e2b75, 0x3f8f8ce6, 0xbebaf8ce, 0xbe0b5190, 0x40682985, 0x3ea4eb1b, 0x3fcdd5f1,
	  0x3efe77f2, 0x3d897834, 0xbfefe7f5, 0x00010002, 0x3f9f0af7, 0x3e2bd641, 0xc095f0f9, 0x00010002,
	  0xbee0dda6, 0xbf4d476c, 0xbfc22033, 0x00010002, 0xbfc5b651, 0x3f4e25e1, 0xbfe6e767, 0x00010002 },
	{ 0x40c3e4bc, 0xbefee477, 0x3e14ca43, 0x40f07892, 0xbf1dd9a8, 0x3ea732bd, 0x3f90841e, 0xc0557e4b,
	  0x3e27d419, 0xbf16f1d1, 0x4097614e, 0xc0df6321, 0x3f8f84af, 0x3ef13b51, 0x3f8acc72, 0x3f2f0ab4,
	  0x3e918ad6, 0x3ea093de, 0x4093e757, 0x00010002, 0x3fa52425, 0xbd02c4de, 0x4108cc06, 0x00010002,
	  0x3e918ad6, 0x3ea093de, 0x4093e757, 0x00010002, 0xbfbcae45, 0x402d7f8f, 0x41964b5b, 0x00010002 },
	{ 0x3f948990, 0xc057e46b, 0x3f317257, 0x3e229dc6, 0x3e7718fc, 0x40b43131, 0x40762eb2, 0x3ea049ff,
	  0xbf9cfded, 0x3fd7bec5, 0x40665e62, 0xbe57a555, 0xbe9de903, 0x40dfa6c5, 0xbfed6c06, 0xc0839368,
	  0xc05b1bd8, 0xc0c7c818, 0x40e3fc9b, 0x00010101, 0xc05b1bd8, 0xc0c7c818, 0x40e3fc9b, 0x00010101,
	  0x3f480f9c, 0xc03de27a, 0x4011796a, 0x00010001, 0x4086d73b, 0xc0946383, 0x3ecb4538, 0x00010002 }
};

/* Give each surface two contacts. The first can move the body and the second can provide support.
   The last surface repeats material 1 so the game must count its velocity only once. */
static void port_set_contacts(s_physlib_component *component, float const *in, unsigned moving_count)
{
	static s_collision_bsp_surface_view surfaces[4];
	static s_physlib_component_contact contacts[2 * NUMBEROF(surfaces)];
	static const unsigned char normal_indices[][3] =
		{ { 0, 1, 2 }, { 9, 10, 11 }, { 3, 4, 5 }, { 12, 13, 14 },
		  { 6, 7, 8 }, { 15, 0, 3 }, { 1, 4, 7 }, { 2, 5, 8 } };

	port_mesh.surfaces = surfaces;
	surfaces[0].material_index = 1;
	surfaces[1].material_index = 2;
	surfaces[2].material_index = 3;
	surfaces[3].material_index = 1;
	memset(contacts, 0, sizeof(contacts));
	for (unsigned i = 0; i < NUMBEROF(contacts); i++)
	{
		unsigned const surface = i / 2;
		contacts[i].rigid_body_index_a = 0;
		contacts[i].surface_index = surface;
		for (int j = 0; j < k_real_axis_count; j++)
			contacts[i].normal.n[j] = in[normal_indices[i][j]];
		if (i % 2 == 0 && (surface < moving_count || surface == NUMBEROF(surfaces) - 1))
			contacts[i].surface_flags = k_physlib_contact_moving_surface_flag;
	}
	component->contacts.data = contacts;
	component->contacts.size = NUMBEROF(contacts);
}

/* Read the three material velocities from the same inputs as the normals. */
static void port_set_velocities(float const *in)
{
	static const unsigned char velocity_indices[][3] = { { 9, 14, 3 }, { 12, 1, 6 }, { 15, 4, 9 } };

	for (unsigned i = 0; i < NUMBEROF(velocity_indices); i++)
	{
		unsigned const material = i + 1;
		for (int j = 0; j < k_real_axis_count; j++)
			port_speed[material].n[j] = in[velocity_indices[i][j]];
	}
}

/* Run one case and write the body's velocity and packed property changes to out.
   disable_pushes sets the component's ignores_surface_velocity. */
static void port_run_surface_case(float const *in, float *out, unsigned moving_count, bool disable_pushes)
{
	/* The component's destructor would try to free the test's contacts. */
	alignas(s_physlib_component) static byte room[sizeof(s_physlib_component)];
	s_physlib_component *component = (s_physlib_component *)room;
	static s_physlib_component_rigid_body body;
	static c_physlib_entity_view entity;
	byte const port_unset_body_byte = 0x55;

	memset(room, 0, sizeof(room));
	memset(&body, port_unset_body_byte, sizeof(body));
	memset(&entity, 0, sizeof(entity));
	port_set_contacts(component, in, moving_count);
	port_set_velocities(in);
	component->ignores_surface_velocity = disable_pushes;
	body.rigid_body = (c_physlib_rigid_body_view *)&entity;
	port_property_nonzero = port_property_writes = port_property_erases = 0;

	physlib_body_update_surface_velocity(&body, 0, component);

	/* From low byte to high byte, record the mode, whether the property is nonzero, writes and erases. */
	unsigned const word = body.surface_velocity_mode | (port_property_nonzero << 8) |
		(port_property_writes << 16) | (port_property_erases << 24);
	memcpy(out, &body.conveyor_motion, sizeof(vector3f));
	memcpy(out + 3, &word, sizeof(word));
}

/* Each length under test falls just below 0.0001 but rounds to 0.0001 as a float.
   In the first two rows the summed normal is short enough to default to up, so the upward contact
   counts as support. In the other four the summed velocity is too short to normalize. */
static unsigned long const port_limit_bodies[][32] =
{
	{ 0xb8ab2da6, 0x38724f2c, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
	  0x00000000, 0x3e0c9130, 0x00000000, 0x3f800000, 0x3fa465ae, 0x00000000, 0x00000000, 0x3fc4dd00,
	  0x3eafb57c, 0x00000000, 0x00000000, 0x00010002, 0x401e00ac, 0x384a1fce, 0x3dea82ab, 0x00010002,
	  0x3f35f7d4, 0x37f24f2c, 0x00000000, 0x00010002, 0x3eafb57c, 0x00000000, 0x00000000, 0x00010002 },
	{ 0xb83f7f22, 0x38b2fc0f, 0xb7d2cc40, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
	  0x00000000, 0x3fd0dfe0, 0x00000000, 0x3f800000, 0x3f899536, 0x3f057d60, 0xbf347afc, 0x3f474000,
	  0x40828bec, 0xbfe199bc, 0x00000000, 0x00010002, 0x405d6aab, 0xbf3324eb, 0x3fcf5a6a, 0x00010002,
	  0x3fb0aa66, 0xbeb809f8, 0x00000000, 0x00010002, 0x40828bec, 0xbfe199bc, 0x00000000, 0x00010002 },
	{ 0x00000000, 0x3fda4a40, 0x00000000, 0xb81507b1, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
	  0x00000000, 0x388f79f8, 0x00000000, 0x3e99999a, 0xbd7cf680, 0xbf7c3558, 0xb8859365, 0x3fe20008,
	  0x3292eb7c, 0xb288c815, 0xb2189b54, 0x00010101, 0x4002e48a, 0x4002ffe7, 0x38258bc1, 0x00010101,
	  0xbcfcb50f, 0x3f5a4d9a, 0xb7950b67, 0x00010001, 0x3292eb7c, 0xb288c815, 0xb2189b54, 0x00010101 },
	{ 0x3fd1e114, 0xbe1b9d10, 0x3e34fbb0, 0xb77349ee, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
	  0x00000000, 0x3892689b, 0xbf6ba8dc, 0x3e99999a, 0x00000000, 0x00000000, 0xb89309b4, 0x3f707400,
	  0x3295ec23, 0xb296911a, 0xb17920b1, 0x00010002, 0x3f65d3d7, 0xbe14cb67, 0x385dba09, 0x00010002,
	  0x38126ff8, 0xbd9bb746, 0xb6f3562b, 0x00010002, 0x3295ec23, 0xb296911a, 0xb17920b1, 0x00010002 },
	{ 0x380feb48, 0x38c07a96, 0x37a78817, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
	  0x00000000, 0xb89b897d, 0x00000000, 0x3e99999a, 0x3fa6e7ce, 0x00000000, 0x388cac19, 0x3f137e08,
	  0xb29f451b, 0x32900c63, 0x00000000, 0x00010002, 0x3fc88dbf, 0x390ad369, 0xb881a050, 0x00010002,
	  0x3f26eb15, 0x38a6990a, 0x00000000, 0x00010002, 0xb29f451b, 0x32900c63, 0x00000000, 0x00010002 },
	{ 0x37f7047e, 0xb8b4cacd, 0xb82cfc6c, 0x36b440d1, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
	  0x00000000, 0x38bb9f0e, 0xbff0f1f8, 0x3e99999a, 0x00000000, 0x00000000, 0x383a07ac, 0x3f89c808,
	  0x32c01fcc, 0x323e7ea3, 0x30b8944a, 0x00010002, 0x3f65ace3, 0xb8124ef9, 0x38a5c112, 0x00010002,
	  0x320f19c1, 0xb185e5a6, 0x30097b1a, 0x00010002, 0x32c01fcc, 0x323e7ea3, 0x30b8944a, 0x00010002 }
};

/* Run all four cases for each of the first rows requested by the caller.
   Count a row as wrong if any velocity component or packed property word differs from the console's. */
static void port_check_surface_rows(unsigned long const (*bodies)[32], int rows, char const *description, char const *what)
{
	enum { port_case_settings_shift = 3, port_disable_pushes_flag = 1 << 4 };
	int wrong = 0;

	for (int n = 0; n < rows; n++)
	{
		float in[16], out[16];
		memcpy(in, bodies[n], sizeof(in));
		/* The first case uses bits from the last input to choose how many materials move
		   and whether to disable pushes. All three materials supply a velocity. */
		unsigned long const case_settings = bodies[n][NUMBEROF(in) - 1] >> port_case_settings_shift;
		unsigned const moving_count = 1 + case_settings % k_conveyor_material_limit;
		port_run_surface_case(in, out, moving_count, (case_settings & port_disable_pushes_flag) != 0);
		port_run_surface_case(in, out + 4, 3, false);
		port_run_surface_case(in, out + 8, 2, true);
		port_run_surface_case(in, out + 12, 1, false);
		wrong += memcmp(out, &bodies[n][NUMBEROF(in)], sizeof(out)) != 0;
	}
	printf("%d of %d rows %s otherwise than the console's\n", wrong, rows, description);
	port_check(!wrong, what);
}

static void port_test(void)
{
#ifdef __OPTIMIZE__
	int const limit_rows = NUMBEROF(port_limit_bodies);
#else
	int const limit_rows = 2; /* Here normalize3d rounds the length of the summed velocity first, which then reaches the limit. */
#endif

	port_check_surface_rows(port_bodies, NUMBEROF(port_bodies), "of a body's speed from its surfaces",
		"a body's speed from the surfaces under it");
	port_check_surface_rows(port_limit_bodies, limit_rows, "at the limit of 0.0001",
		"a root is held against its limit before it is rounded");
}
