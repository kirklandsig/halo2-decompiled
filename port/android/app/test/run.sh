#!/bin/sh
# Test the Android app on the host with a stand-in game.
# Run the API, controller and tilt checks when their SDK files are available.
set -eu
cd "$(dirname "$0")/.."
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
python3 test/manifest.py
platform="${ANDROID_HOME:-}/platforms/android-35"
sdk="$platform/android.jar"
if test -f "$platform/data/api-versions.xml"; then
    python3 test/api.py "$out"
    "$JAVA_HOME/bin/javac" -cp "$sdk" -d "$out/settings" "$out/io/github/kirklandsig/halo2port/R.java" \
        java/SettingsPage.java java/TiltChoice.java test/SettingsPageTest.java
    "$JAVA_HOME/bin/java" -ea -cp "$out/settings:$sdk" io.github.kirklandsig.halo2port.SettingsPageTest
fi
python3 test/discs.py "$out/discs"
"$JAVA_HOME/bin/javac" -encoding UTF-8 -d "$out" java/Bridge.java java/GameFiles.java java/Copy.java java/DiscImage.java \
    java/Slots.java java/Pad.java java/Touch.java java/Report.java java/LastRun.java java/TiltChoice.java test/Test.java test/DiscTest.java test/TouchTest.java
clang -shared -fPIC -DPORT_ANDROID_TEST -Wall -Wextra -Werror -I../../compat/not_x86 \
    -I"$JAVA_HOME/include" -I"$JAVA_HOME/include/linux" bridge.c test/game.c \
    ../../link/disc_copy.c ../../link/map_file.c ../../runtime/disc_image.c ../../runtime/disc_files.c -o "$out/libbridge.so"
"$JAVA_HOME/bin/java" -ea -Xcheck:jni -Djava.awt.headless=true -Djava.library.path="$out" \
    -Djava.io.tmpdir="$out" -cp "$out" io.github.kirklandsig.halo2port.Test "$out/discs"

# Compile the controller and tilt tests separately. Each defines its own Bridge.
# The controller test also defines an Overlay.
if test -f "$sdk"; then
    "$JAVA_HOME/bin/javac" -cp "$sdk" -d "$out/pads" java/Pads.java java/Pad.java java/Slots.java test/pads/*.java
    "$JAVA_HOME/bin/java" -ea -cp "$out/pads:$sdk" io.github.kirklandsig.halo2port.PadsTest
    "$JAVA_HOME/bin/javac" -cp "$sdk" -d "$out/tilt" java/Tilt.java test/tilt/*.java
    "$JAVA_HOME/bin/java" -ea -cp "$out/tilt:$sdk" io.github.kirklandsig.halo2port.TiltTest
fi
