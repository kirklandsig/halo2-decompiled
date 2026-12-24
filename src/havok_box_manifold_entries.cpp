// @flags /O2 /GL-
// Havok (third-party physics library): the manifold of a pair of boxes, a list of up to eight contacts: how
// it starts out empty and how a contact is taken out.

// The key of a contact: the two box features that touch, and the contact's id.
struct s_havok_box_manifold_entry
{
	unsigned short first;
	unsigned short second;
	unsigned short contact_id;
};

// The unknown bytes hold the shared normal in the frames of both boxes. face_contact_count is the number of
// contacts that are a corner on a face, and changed tells that the manifold needs no more contacts.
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

// Removes a contact by moving the last one into its place. The manifold may need more contacts after that, so
// the flag is cleared. The two bodies, a and b, are not used.
// @retail 0x308180
void c_havok_box_contact_manifold::remove(int index, long a, long b)
{
	s_havok_box_manifold_entry *last = &entries[count - 1];
	changed = false;
	entries[index] = *last;
	count--;
}

// Starts an empty manifold. The eight ids are cleared one after another without a loop to match the
// original's code.
// @retail 0x3081b0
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
