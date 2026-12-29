// Check which corner the collision test drops when an edge meets a triangle.
// The last corner takes the place of the one that drops out. If the edge's second end lies outside two sides
// of the triangle, the test uses the saved dot products to decide which corner to drop.
// It compares products of the saved dot products and their changes. The console leaves these products unrounded.

#include "../../../src/physics_library/contacts/physlib_convex_triangle_tests.cpp"
#include <string.h>
#include "check.h"

static void port_test(void)
{
	/* Each row holds three corners, two endpoints, the saved dot
	   products and the index of the corner the console drops. */
	static struct { unsigned long given[15], kept[3]; int dropped; } const facets[] =
	{
		{ { 0x3e86d584, 0xbf1b724e, 0xbf015f22, 0xbe791608, 0x3cf096c0, 0xbec7c8dc,
		  0xbe9af22c, 0xbf2970e6, 0x3edfbb8c, 0x3f65ecca, 0x3e9b36ec, 0xbf7658e0,
		  0x3fdea591, 0xbd892f40, 0xbebb5b70 },
		  { 0x3f1f69b5, 0xbdd1bccd, 0xbe358537 }, 2 },
		{ { 0x3f1739f0, 0xbe25ff90, 0x3e2de4e8, 0xbea6a7b8, 0x3ece763c, 0xbf3ee42c,
		  0xbed9b984, 0x3e3d1158, 0x3f2912e4, 0xbf74539c, 0x3f0cff42, 0x3f644d76,
		  0xbfb178f7, 0x3f00c656, 0x3f904fb1 },
		  { 0x3f435233, 0x3b605599, 0xbfc9b64a }, 1 },
		{ { 0x3e0d6a58, 0xbf79cc8a, 0x3f6423d2, 0xbdab38f0, 0x3ef54f94, 0x3ec5b72c,
		  0x3f2fdf1e, 0x3ed9837c, 0x3f41c81a, 0x3f204b0e, 0x3f777cea, 0xbe36b7f0,
		  0x3c4bbe80, 0x3eb6f820, 0xbf8c5210 },
		  { 0xbe319542, 0x401587e3, 0xbf47b793 }, 0 },
		{ { 0xbce34780, 0xbd14e200, 0xbe679f48, 0xbea012f0, 0xbcc4b9c0, 0x3d127d80,
		  0x3f695772, 0xbf0f5d06, 0x3f343938, 0xbf69e958, 0x3d77cb60, 0x3f54e45a,
		  0xbfdf030b, 0xbd72fb20, 0x3f80f87d },
		  { 0xbf16b396, 0x3f3f49d0, 0xbca18ada }, 2 },
		{ { 0x3d99ea50, 0x3e17d378, 0xbe458268, 0x3ee7ef3c, 0xbee79ad8, 0xbf2915e4,
		  0x3d239380, 0x3ec7a290, 0x3f75615a, 0xbecfccdc, 0x3f4fcaea, 0x3f52683c,
		  0x3e968328, 0x3f178974, 0xbdf48510 },
		  { 0x3eb152b5, 0xbdae4911, 0xbc18d2cb }, 2 },
		{ { 0xbf030272, 0xbe640bb0, 0xbf01f822, 0xbe3d5df0, 0x3e856414, 0xbd936120,
		  0xbf762e4c, 0x3e16f920, 0xbf33b5de, 0x3e9990f8, 0x3efcc510, 0xbf0f2a08,
		  0xbc205200, 0xbf015d3a, 0xbfb4ad83 },
		  { 0x3ece8824, 0xbe07dbf9, 0xbdbc56c6 }, 2 }
	};
	enum { count = sizeof(facets) / sizeof(facets[0]) };
	s_physlib_recompute_plane_flag const reuse_saved_plane(false);
	long const segment_on_first_shape = 1;
	int wrong = 0;

	for (int i = 0; i < count; i++)
	{
		static __attribute__((aligned(16))) c_physlib_convex_feature_reducer search;
		s_physlib_search_segment segment;
		s_physlib_triangle_with_sources triangle, before;
		int ends = k_segment_endpoint_count, corners = k_physlib_triangle_corner_count, dropped = corners - 1;
		memset(&search, 0, sizeof(search));
		memset(&segment, 0, sizeof(segment));
		memset(&triangle, 0, sizeof(triangle));
		for (int j = 0; j < corners; j++)
			memcpy(&triangle.corners[j], &facets[i].given[3 * j], 3 * sizeof(float));
		for (int j = 0; j < ends; j++)
			memcpy(&segment.ends[j], &facets[i].given[3 * (corners + j)], 3 * sizeof(float));
		memcpy(&search.edge_dots, facets[i].kept, sizeof(facets[i].kept));
		before = triangle;
		search.physlib_convex_reduce_segment_triangle(&segment, &triangle, &ends, &corners,
			reuse_saved_plane, segment_on_first_shape);

		/* If neither remaining slot holds the old last corner, that corner itself was dropped. */
		for (int j = 1; j >= 0; j--)
			if (memcmp(&triangle.corners[j], &before.corners[2], 3 * sizeof(float)) == 0)
				dropped = j;
		wrong += corners != 2 || dropped != facets[i].dropped;
	}
	printf("%d of %d triangles lose another corner than on the console\n", wrong, count);
	port_check(!wrong, "the corner a triangle loses to an edge");
}
