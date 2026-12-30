"""Check the app's Java calls and constants against its minimum Android API.
Also check that Play.java and TouchPicture.java refer to displayCutout()
and that Play.java refers to setMargins().

Run it in port/android/app as python3 test/api.py OUT. It builds the app's resources into an existing folder OUT
and leaves R.java there. run.sh compiles the tests of the pages with that file."""

import os
from pathlib import Path
import subprocess
import sys
import xml.etree.ElementTree as xml


def introduced(owner, name):
    """Return the API level of the first matching declaration, or None if no member matches."""
    cls = classes[owner]
    for item in cls:
        if item.get("name") == name:
            return int(item.get("since", cls.get("since")))
    # Look for inherited members too. Both the class and the member
    # must exist at the API level we return.
    for base in cls:
        if base.tag in ("extends", "implements"):
            level = introduced(base.get("name"), name)
            if level:
                return max(int(cls.get("since")), level)
    return None


out = Path(sys.argv[1])
sdk = Path(os.environ["ANDROID_HOME"])
platform = sdk / "platforms/android-35"
versions = platform / "data/api-versions.xml"
if not versions.exists():
    sys.exit("missing " + str(versions))
classes = {c.get("name"): c for c in xml.parse(versions).findall("class")}
minimum = int(xml.parse("AndroidManifest.xml").find("uses-sdk").get(
    "{http://schemas.android.com/apk/res/android}minSdkVersion"))
tools = sdk / "build-tools/35.0.1"
jar = platform / "android.jar"
subprocess.run([tools / "aapt2", "compile", "--dir", "res", "-o", out / "res.zip"], check=True)
subprocess.run([tools / "aapt2", "link", "-I", jar, "--manifest", "AndroidManifest.xml",
                "--java", out, "-o", out / "res.apk", out / "res.zip"], check=True)
boot = os.pathsep.join(map(str, [jar, tools / "core-lambda-stubs.jar"]))
uses = subprocess.check_output([Path(os.environ["JAVA_HOME"]) / "bin/java", "test/Api.java",
                                boot, *Path("java").glob("*.java"), *out.rglob("R.java")], text=True).splitlines()
# The touch controls and the game surface must each account for a cutout.
for file in ("Play.java", "TouchPicture.java"):
    assert any("WindowInsets$Type displayCutout()" in line and file in line for line in uses), file
assert any(" setMargins(IIII)" in line and "Play.java" in line for line in uses)
print("PASS cutout insets for touch and game surface margins")

# A reference can rely on the manifest minimum or a stronger SDK_INT guard.
errors = 0
for line in uses:
    guard, owner, name, where = line.split(" ", 3)
    level = introduced(owner, name)
    if not level or level > max(minimum, int(guard)):
        print(f"{where} {owner}.{name} needs API {level}")
        errors += 1
print(f"API {minimum}: checked {len(uses)} Java references, {errors} errors")
sys.exit(bool(errors))
