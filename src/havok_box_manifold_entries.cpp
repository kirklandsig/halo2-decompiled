// @flags /O2 /GL-
// Havok (third-party physics library): a list of up to eight id pairs:
// removing one by moving the last into its place, and the constructor.

struct s_havok_box_manifold_entry
{
	unsigned short first;
	unsigned short second;
	unsigned short contact_id;
};

class c_havok_box_contact_manifold
{
public:
	char unknown0[0x20];
	s_havok_box_manifold_entry entries[8];
	long face_contact_count;
	int count;
	bool changed;

	void remove(int index, long a, long b);
	c_havok_box_contact_manifold();
};

// @retail 0x308180
void c_havok_box_contact_manifold::remove(int index, long a, long b)
{
	s_havok_box_manifold_entry *last = &entries[count - 1];
	changed = false;
	entries[index] = *last;
	count--;
}

// Tracks up to eight contact entries and the shared normal in two coordinate frames.
// @retail 0x3081b0
// the eight entries are cleared one after another, walking a pointer: retail
// has no loop here
c_havok_box_contact_manifold::c_havok_box_contact_manifold()
{
	s_havok_box_manifold_entry *e = entries;
	e->contact_id = 0;
	e++;
	e->contact_id = 0;
	e++;
	e->contact_id = 0;
	e++;
	e->contact_id = 0;
	e++;
	e->contact_id = 0;
	e++;
	e->contact_id = 0;
	e++;
	e->contact_id = 0;
	e++;
	e->contact_id = 0;
	e++;
	count = 0;
	face_contact_count = 0;
	changed = false;
}
