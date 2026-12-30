"""Keep the Android app's Wi-Fi hint in step with the game's interface list."""
import re
from pathlib import Path

PORT = Path(__file__).resolve().parents[1] / "port"


def test_system_link_interface_names():
    host = (PORT / "online/online_host_android.c").read_text(encoding="utf-8")
    app = (PORT / "android/app/java/SystemLink.java").read_text(encoding="utf-8")

    names = re.search(r'names\[\]\s*=\s*\{([^}]*)\}', host)
    pattern = re.search(r'name\.matches\("\(([^)]+)\)\[0-9\]\*"\)', app)
    assert names and pattern
    prefixes = re.findall(r'"([^"]+)"', names.group(1))
    assert sorted(prefixes) == sorted(pattern.group(1).split("|"))
