// @flags /O2 /Gr /arch:SSE
#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"

extern s_record_pool *g_51ecb4;
void flock_update(long arg_0);

struct s_flock_update_iterator
{
	byte *field_0;
	s_record_pool_iterator field_4;
	long field_10;
};

__forceinline byte *flock_update_iterator_next(s_flock_update_iterator *arg_0)
{
	byte *local_0 = NULL;
	if (g_4f55d0->active)
	{
		local_0 = data_iterator_next_inlined(&arg_0->field_4);
		arg_0->field_0 = local_0;
	}
	return local_0;
}

// Updates every allocated flock while AI is active.
// @retail 0x293830
void flock_update_all()
{
	s_flock_update_iterator local_0;
	if (g_4f55d0->active)
	{
		local_0.field_4.data = g_51ecb4;
		local_0.field_4.index = NONE;
	}
	while (flock_update_iterator_next(&local_0) != NULL)
		flock_update(local_0.field_4.datum_index);
}
