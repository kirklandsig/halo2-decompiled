"""Check the watch's card choices without a Vulkan loader."""

from pathlib import Path
import subprocess
import tempfile
import unittest


class WatchCard(unittest.TestCase):
    def test_choices(self):
        """Every name accepted by the lookup should appear in the diagnostic."""
        source = """
#include "vulkan_watch.h"
int main(void)
{
    for (int i = 1; i < CARD_COUNT; i++)
    {
        puts(made_cards[i].word);
        if (card_named(made_cards[i].word) != i)
            return 1;
    }
    return card_named("unknown") != NO_CARD;
}
"""
        root = Path(__file__).resolve().parents[2]
        host = root / "port/graphics/host"
        build = root / "build"
        build.mkdir(exist_ok=True)
        with tempfile.TemporaryDirectory(dir=build) as folder:
            program = Path(folder) / "cards"
            subprocess.run(["clang", "-I", host, "-ffunction-sections", "-fdata-sections", "-Wl,--gc-sections",
                            host / "vulkan_watch_card.c", "-x", "c", "-", "-o", program],
                           input=source, text=True, check=True)
            result = subprocess.run([program], capture_output=True, text=True, check=True)
        names = result.stdout.splitlines()
        self.assertTrue(names)
        for name in names:
            self.assertIn(name, result.stderr.replace(",", "").split())


if __name__ == "__main__":
    unittest.main()
