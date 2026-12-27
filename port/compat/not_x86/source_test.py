#!/usr/bin/env python3
"""Check that the ARM source rewrite removes the copy constructor in both
physics world files so callers pass the one-byte option by value."""

import unittest

import source


class WorldOptionTest(unittest.TestCase):
    def test_copy_constructor(self):
        """Remove exactly one copy constructor and keep the ordinary constructor."""
        ordinary = "Option(byte value) : bits(value) {}\n"
        copy = "Option(Option const &other) : bits(other.bits) {}\n"
        for name in ("src/havok_world_creation.cpp", "src/havok_world_object_dispatch.cpp"):
            with self.subTest(file=name):
                self.assertEqual(source.changed(name, ordinary + copy), ordinary + "\n")
                for count in (0, 2):
                    with self.assertRaises(source.Unknown):
                        source.changed(name, ordinary + copy * count)
        self.assertEqual(source.changed("other.cpp", copy), copy)


if __name__ == "__main__":
    unittest.main()
