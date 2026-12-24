// @flags /O2 /GL-
// Havok (third-party physics library): taking the two endpoints of a box out of a sorted axis of the
// three-axis sweep (havok_axis_sweep.h).

class c_havok_endpoint_array_view
{
public:
	long *data;
	int size;

	void remove_two(int first, int second);
};

// Removes the entries at two indices and keeps the order of the rest. `first` must be the lower index.
// @retail 0x2dffa0
void c_havok_endpoint_array_view::remove_two(int first, int second)
{
	long *p = data + first;
	long *end = data + second - 1;
	for (; p < end; p++)
	{
		p[0] = p[1];
	}
	end = data + size - 2;
	size -= 2;
	for (; p < end; p++)
	{
		p[0] = p[2];
	}
}
