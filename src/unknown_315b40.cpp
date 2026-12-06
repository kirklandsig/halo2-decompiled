// @flags /O2 /GL-
// Runtime class-descriptor getters. The three newly defined objects have
// 40-byte extents, as used by the startup calls at 0x3793f0..0x37950e.
#include "tagged_objects_2e4ff0.h"
#include "descriptor_callbacks.h"

// Install the descriptor's virtual table, reference count and callback table
// through the same constructor as the retail startup registration.
registered_descriptor::registered_descriptor(descriptor_callback const *operations)
	: descriptor(0, 0, operations, 0, 0, 0, 0, 0)
{
}

struct s_class_descriptor_315b40
{
	unsigned long dispatch;
	unsigned short memory_size;
	unsigned short references;
	char const *name;
	void *parent;
	long interface_count;
	long object_size;
	void *enums;
	long enum_count;
	void *members;
	long member_count;
};
typedef char assert_descriptor_315b40[sizeof(s_class_descriptor_315b40) == 40 ? 1 : -1];
s_class_descriptor_315b40 g_480ac8;
s_class_descriptor_315b40 g_480b18;
s_class_descriptor_315b40 g_480b40;
// These singleton types and definitions already belong to unknown_3109b0.cpp.
struct object_480af0;
struct object_480b90;
extern object_480af0 g_480af0;
extern object_480b90 g_480b90;

// @retail 0x315b40
s_class_descriptor_315b40 *__cdecl function_315b40()
{
	return &g_480ac8;
}
// @retail 0x315b70
object_480af0 *__cdecl function_315b70()
{
	return &g_480af0;
}
// @retail 0x315b90
s_class_descriptor_315b40 *__cdecl function_315b90()
{
	return &g_480b18;
}
// @retail 0x315bd0
void *class_30bf50::v3()
{
	return &g_480b40;
}
// @retail 0x319290
object_480b90 *__cdecl function_319290()
{
	return &g_480b90;
}

class blocked_convex_2fd8d0;
class box_2fe6d0;
class c_2dbfc0;
class c_2dfbf0;
class c_3101c0;
class c_311ba0;
struct c_contact_query_bounds_info;
class c_contact_query_bounds_volume;
struct c_contact_query_transform_info;
class c_contact_query_transform_volume;
struct c_shape_library_base_a;
class c_1c5910;
typedef c_1c5910 child_holder_2fc040;
struct child_info_2df7d0;
class class_2d9570;
class class_2dbcc0;
struct class_2df1f0;
class class_2df5b0;
class class_2df840;
class class_2fc0e0;
class class_2fc200;
class class_2fc4e0;
class class_2fc610;
class class_2fc820;
class class_2fe170;
class class_2fe3f0;
class class_30afc0;
class class_30aff0;
class class_30c330;
class class_3115a0;
struct description_2fd8d0;
struct description_30afc0;
struct description_3115a0;
struct description_315ba0;
class eight_values_2d96c0;
struct info_2dbf10;
struct info_2fc040;
struct info_2fe200;
struct lists_2fc200;
class object_30c200;
struct out_2fc820;
struct owner_30d480;
struct c_pair_shape;
typedef c_pair_shape pair_2fe200;
struct pair_filter_settings_2dfb30;
class placed_shape_312800;
struct pointers_30c650;
class points_2fca10;
struct points_info_2fca10;
struct radius_info_2de750;
struct record_30c200;
class referenced_2d88a0;
struct s_1c3d00;
struct s_2d9570;
struct s_2da010;
struct s_2dbcc0;
struct s_2dc030;
struct s_2df5b0;
struct s_2df840;
struct s_2fc0e0;
struct s_2fc4e0;
struct s_2fcb70;
struct s_2fe170;
struct s_2fe3f0;
struct s_3111d0;
struct s_311340;
class triangle_2fcaf0;
class triangle_2fcb70;
struct triangle_info_2fcaf0;
class two_arrays_2fd170;
class two_arrays_2fdf00;
struct values_2d96c0;

points_2fca10 *__cdecl function_2fc550(points_info_2fca10 const &);
void __cdecl function_2fc5b0(void *);
void __cdecl function_2fc640(class_2fc610 *);
void __cdecl function_2fc530(class_2fc820 const *, out_2fc820 *);
void __cdecl function_2fe250(class_2df1f0 *, long const *);
class_2fdcf0 *__cdecl function_2fd0b0(void const *);
void __cdecl function_2fd110(void *);
void __cdecl function_2fd200(two_arrays_2fd170 *);
void __cdecl function_2fd090(blocked_convex_2fd8d0 const *, description_2fd8d0 *);
referenced_2d88a0 *__cdecl function_2fde40(lists_2fc200 const *);
void __cdecl function_2fdea0(void *);
void __cdecl function_2fdf90(two_arrays_2fdf00 *);
void __cdecl function_2fde10(class_2fc200 const *, lists_2fc200 *);
void __cdecl function_2fde20(class_2fc0e0 *, s_2fc0e0 const *);
c_contact_query_transform_volume *__cdecl function_30b640(c_contact_query_transform_info const *);
void __cdecl function_30b6b0(void *);
void __cdecl function_30b6f0(s_1c3d00 *);
void __cdecl function_30b5f0(placed_shape_312800 const *, description_315ba0 *);
void __cdecl function_30b600(placed_shape_312800 *, description_315ba0 const *);
c_3101c0 *__cdecl function_311140(s_3111d0 const &);
void __cdecl function_3112a0(void *);
void function_175f40();
void __cdecl function_3111a0(object_30c200 const *, record_30c200 *);
void __cdecl function_3111b0(class_30c330 *, void const *);
void __cdecl function_30d480(owner_30d480 const *, pointers_30c650 *);
c_311ba0 *__cdecl function_3112e0(const s_311340 *);
void __cdecl function_3113d0(void *);
void __cdecl function_3112b0(class_3115a0 const *, description_3115a0 *);
void __cdecl function_3112c0(class_3115a0 *, description_3115a0 const *);
c_contact_query_bounds_volume *__cdecl function_3122b0(c_contact_query_bounds_info const *);
void __cdecl function_312330(void *);
void __cdecl function_312280(class_30afc0 const *, description_30afc0 *);
void __cdecl function_312290(class_30aff0 *, void const *);
eight_values_2d96c0 *__cdecl function_2da070(values_2d96c0 const &);
void __cdecl function_2da010(s_2da010 *);
void __cdecl function_2da000(class_2d9570 const *, s_2d9570 *);
c_2dbfc0 *__cdecl function_2dc060(info_2dbf10 const &);
void __cdecl function_2dc0e0(void *);
void __cdecl function_2dc0c0(class_2dbcc0 const *, s_2dbcc0 *);
void __cdecl function_2dc0d0(c_2dbfc0 *, s_2dc030 const *);
c_2dfbf0 *__cdecl function_2fba40(pair_filter_settings_2dfb30 const &);
void __cdecl function_2fbad0(void *);
void __cdecl function_2fbaa0(class_2df840 const *, s_2df840 *);
void __cdecl function_2fbab0(class_2df840 *, const s_2df840 *);
child_holder_2fc040 *__cdecl function_2fc040(info_2fc040 const &);
void __cdecl function_2fbff0(void *);
void __cdecl function_2fbfd0(class_2fc4e0 const *, s_2fc4e0 *);
triangle_2fcaf0 *__cdecl function_2fcaf0(triangle_info_2fcaf0 const &);
void __cdecl function_2fca80(void *);
void __cdecl function_2fca60(triangle_2fcb70 const *, s_2fcb70 *);
c_shape_library_base_a *__cdecl function_2fdff0(child_info_2df7d0 const &);
void __cdecl function_2fe050(void *);
void __cdecl function_2fdfd0(class_2df5b0 const *, s_2df5b0 *);
pair_2fe200 *__cdecl function_2fe0c0(info_2fe200 const &);
void __cdecl function_2fe120(void *);
void __cdecl function_2fe0a0(class_2fe170 const *, s_2fe170 *);
box_2fe6d0 *__cdecl function_2fe270(radius_info_2de750 const &);
void __cdecl function_2fe2d0(void *);
void __cdecl function_2fe240(class_2fe3f0 const *, s_2fe3f0 *);

// Retail startup 0x378b60 passes these operations to the descriptor at 0x4801ac.
extern descriptor_callback const g_411fa8[6] =
{
	(descriptor_callback)function_2da070,
	(descriptor_callback)function_2da010,
	(descriptor_callback)function_175f40,
	(descriptor_callback)function_2da000,
	(descriptor_callback)function_175f40,
	0
};

// Retail startup 0x378bc0 passes these operations to the descriptor at 0x48027c.
extern descriptor_callback const g_412368[6] =
{
	(descriptor_callback)function_2dc060,
	(descriptor_callback)function_2dc0e0,
	(descriptor_callback)function_175f40,
	(descriptor_callback)function_2dc0c0,
	(descriptor_callback)function_2dc0d0,
	0
};

// Retail startup 0x378d60 passes these operations to the descriptor at 0x48039c.
extern descriptor_callback const g_413090[6] =
{
	(descriptor_callback)function_2fba40,
	(descriptor_callback)function_2fbad0,
	(descriptor_callback)function_175f40,
	(descriptor_callback)function_2fbaa0,
	(descriptor_callback)function_2fbab0,
	0
};

// Retail startup 0x378dd0 passes these operations to the descriptor at 0x4803ec.
extern descriptor_callback const g_413178[6] =
{
	(descriptor_callback)function_2fc040,
	(descriptor_callback)function_2fbff0,
	(descriptor_callback)function_175f40,
	(descriptor_callback)function_2fbfd0,
	(descriptor_callback)function_2fe250,
	0
};

// Retail startup 0x378e40 passes these operations to the descriptor at 0x48043c.
extern descriptor_callback const g_4131fc[6] =
{
	(descriptor_callback)function_2fc550,
	(descriptor_callback)function_2fc5b0,
	(descriptor_callback)function_2fc640,
	(descriptor_callback)function_2fc530,
	(descriptor_callback)function_2fe250,
	0
};

// Retail startup 0x378e80 passes these operations to the descriptor at 0x480464.
extern descriptor_callback const g_413264[6] =
{
	(descriptor_callback)function_2fcaf0,
	(descriptor_callback)function_2fca80,
	(descriptor_callback)function_175f40,
	(descriptor_callback)function_2fca60,
	(descriptor_callback)function_2fe250,
	0
};

// Retail startup 0x378ec0 passes these operations to the descriptor at 0x48048c.
extern descriptor_callback const g_4132b4[6] =
{
	(descriptor_callback)function_2fd0b0,
	(descriptor_callback)function_2fd110,
	(descriptor_callback)function_2fd200,
	(descriptor_callback)function_2fd090,
	(descriptor_callback)function_2fe250,
	0
};

// Retail startup 0x378f00 passes these operations to the descriptor at 0x4804b4.
extern descriptor_callback const g_413324[6] =
{
	(descriptor_callback)function_2fde40,
	(descriptor_callback)function_2fdea0,
	(descriptor_callback)function_2fdf90,
	(descriptor_callback)function_2fde10,
	(descriptor_callback)function_2fde20,
	0
};

// Retail startup 0x378f70 passes these operations to the descriptor at 0x480504.
extern descriptor_callback const g_413394[6] =
{
	(descriptor_callback)function_2fdff0,
	(descriptor_callback)function_2fe050,
	(descriptor_callback)function_175f40,
	(descriptor_callback)function_2fdfd0,
	(descriptor_callback)function_2fe250,
	0
};

// Retail startup 0x378fb0 passes these operations to the descriptor at 0x48052c.
extern descriptor_callback const g_4133e0[6] =
{
	(descriptor_callback)function_2fe0c0,
	(descriptor_callback)function_2fe120,
	(descriptor_callback)function_175f40,
	(descriptor_callback)function_2fe0a0,
	(descriptor_callback)function_2fe250,
	0
};

// Retail startup 0x378ff0 passes these operations to the descriptor at 0x480554.
extern descriptor_callback const g_413428[6] =
{
	(descriptor_callback)function_2fe270,
	(descriptor_callback)function_2fe2d0,
	(descriptor_callback)function_175f40,
	(descriptor_callback)function_2fe240,
	(descriptor_callback)function_2fe250,
	0
};

// Retail startup 0x3790a0 passes these operations to the descriptor at 0x4805b8.
extern descriptor_callback const g_4137f4[6] =
{
	(descriptor_callback)function_30b640,
	(descriptor_callback)function_30b6b0,
	(descriptor_callback)function_30b6f0,
	(descriptor_callback)function_30b5f0,
	(descriptor_callback)function_30b600,
	0
};

// Retail startup 0x3790d0 passes these operations to the descriptor at 0x4805e0.
extern descriptor_callback const g_413bf8[6] =
{
	(descriptor_callback)function_311140,
	(descriptor_callback)function_3112a0,
	(descriptor_callback)function_175f40,
	(descriptor_callback)function_3111a0,
	(descriptor_callback)function_3111b0,
	(descriptor_callback)function_30d480
};

// Retail startup 0x379110 passes these operations to the descriptor at 0x480608.
extern descriptor_callback const g_414108[6] =
{
	(descriptor_callback)function_3112e0,
	(descriptor_callback)function_3113d0,
	(descriptor_callback)function_30b6f0,
	(descriptor_callback)function_3112b0,
	(descriptor_callback)function_3112c0,
	0
};

// Retail startup 0x379150 passes these operations to the descriptor at 0x480630.
extern descriptor_callback const g_4144c4[6] =
{
	(descriptor_callback)function_3122b0,
	(descriptor_callback)function_312330,
	(descriptor_callback)function_30b6f0,
	(descriptor_callback)function_312280,
	(descriptor_callback)function_312290,
	0
};
