// @flags /O2 /GL-
// The contact manifold stores up to eight contacts for a pair of boxes. Removing a contact
// leaves the others packed together so the next search can reuse the last slot.

enum
{
	k_havok_box_manifold_capacity = 8
};

// Each entry identifies the two features that touch and stores the contact ID.
struct s_havok_box_manifold_entry
{
	unsigned short first;
	unsigned short second;
	unsigned short contact_id;
};

// The manifold caches the shared normal in the frames of both boxes. face_contact_count is the number of
// contacts that are a corner on a face, and is_full tells that the manifold needs no more contacts.
class c_havok_box_contact_manifold
{
public:
	char cached_normals[0x20];
	s_havok_box_manifold_entry entries[k_havok_box_manifold_capacity];
	long face_contact_count;
	int count;
	bool is_full;

	void remove(int index, long first_body, long second_body);
	c_havok_box_contact_manifold();
};

// Moves the last entry into the gap and clears the completion flag so the pair can gain contacts.
// The caller adjusts face_contact_count when removing a face contact. The body arguments are unused.
// @retail 0x308180
void c_havok_box_contact_manifold::remove(int index, long first_body, long second_body)
{
	s_havok_box_manifold_entry *last = &entries[count - 1];
	is_full = false;
	entries[index] = *last;
	count--;
}

// Starts an empty manifold. The eight ids are cleared one after another without a loop to match the
// original's code.
// @retail 0x3081b0
c_havok_box_contact_manifold::c_havok_box_contact_manifold()
{
	s_havok_box_manifold_entry *entry = entries;
	entry->contact_id = 0;
	entry++;
	entry->contact_id = 0;
	entry++;
	entry->contact_id = 0;
	entry++;
	entry->contact_id = 0;
	entry++;
	entry->contact_id = 0;
	entry++;
	entry->contact_id = 0;
	entry++;
	entry->contact_id = 0;
	entry++;
	entry->contact_id = 0;
	entry++;
	count = 0;
	face_contact_count = 0;
	is_full = false;
}
