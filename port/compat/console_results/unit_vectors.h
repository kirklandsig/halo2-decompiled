/* Provides the vectors and console results that unit_vector.cpp and unit_vector_copies.cpp use to test normalization.
   Each row holds a vector, its length and the unit vector as float bits. Rounding the products and sums to float
   before taking the square root moves each length by one step in the last bit. */
static unsigned long const port_vectors[][7] =
{
	{ 0x3f6de45f, 0x3f4f3450, 0x3e0d883c, 0x3f9eba5a, 0x3f3fd6bf, 0x3f271788, 0x3de4442a },
	{ 0x3e169821, 0xbedc341c, 0xbf5f8218, 0x3f7bfbcb, 0x3e18fe9f, 0xbedfb6a3, 0xbf63121b },
	{ 0x3e8265b5, 0xbd8a3cfd, 0x3eb7958b, 0x3ee3d15d, 0x3f128730, 0xbe1b56c8, 0x3f4e4b5f },
	{ 0x3e3dcac1, 0xbeb84b44, 0xbe8b4f5b, 0x3ef9c0e4, 0x3ec289f1, 0xbf3ce741, 0xbf0ecb52 },
	{ 0xbebfd343, 0xbe85fc80, 0x3e43d535, 0x3efda5ad, 0xbf419ac8, 0xbf073aac, 0x3ec5a63f },
	{ 0xbf05c9bf, 0xbf200dd9, 0xbe04a3de, 0x3f5339b0, 0xbf2225dd, 0xbf41fb50, 0xbe20c1b1 },
	{ 0x3d1bc54c, 0xbed8056b, 0xbea2bee2, 0x3f07951c, 0x3d930f28, 0xbf4bf0af, 0xbf19a4e2 },
	{ 0x3f1cb2b9, 0x3f25a1a1, 0xbf7c2857, 0x3fa9faa2, 0x3eebff81, 0x3ef973be, 0xbf3de21c },
};

/* Runs one normalization routine on every row and checks the length and the unit vector bit for bit.
   normalize scales the vector in place and returns its original length. what names the check in the output. */
static void port_normal(real (*normalize)(vector3f *), char const *what)
{
	int const count = NUMBEROF(port_vectors);
	int wrong = 0;

	for (int i = 0; i < count; i++)
	{
		vector3f v = *(vector3f const *)port_vectors[i];
		real volatile length = normalize(&v);
		wrong += *(unsigned long *)&length != port_vectors[i][3] || memcmp(&v, &port_vectors[i][4], sizeof(v));
	}
	printf("%d of %d vectors otherwise than the console's\n", wrong, count);
	port_check(!wrong, what);
}
