"""Check the device choice shared by the drawing thread and race tests."""

import os
from pathlib import Path
import sys
import unittest
from unittest.mock import patch

sys.path.append(str(Path(__file__).resolve().parents[1]))
import second_tests


class SecondTests(unittest.TestCase):
    @patch.dict(os.environ, clear=True)
    def test_device_default_and_overrides(self):
        self.assertEqual(second_tests.vulkan_device(), second_tests.SOFTWARE_VULKAN_DEVICE)
        for value in ("test card", ""):
            os.environ["HALO2_PORT_VULKAN_DEVICE"] = value
            self.assertEqual(second_tests.vulkan_device(), value)


if __name__ == "__main__":
    unittest.main()
