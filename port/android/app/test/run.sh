#!/bin/sh
# Test the Android app on the host with a stand-in game.
# Run the API, page, controller, overlay and tilt checks when their SDK files are available.
set -eu
cd "$(dirname "$0")/.."
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
python3 test/manifest.py
platform="${ANDROID_HOME:-}/platforms/android-35"
sdk="$platform/android.jar"
# The gamepads, their buttons and the touch controls, which most of the tests below need.
gamepads="java/Pad.java java/Slots.java java/Pushes.java java/PadList.java java/Touch.java java/ButtonChoice.java
    java/ConsoleButton.java"
# The player's choices on the settings page.
choices="java/PictureChoice.java java/LanguageChoice.java java/ShadingChoice.java java/SecondCoreChoice.java
    java/ControllerChoice.java java/TouchChoice.java java/TiltChoice.java"
if test -f "$platform/data/api-versions.xml"; then
    python3 test/api.py "$out"
    # The two pages. The one of the controller's buttons has stand-ins for its window and for the controller.
    resources="$out/io/github/kirklandsig/halo2port/R.java"
    buttons="$gamepads java/Pads.java java/ButtonsPage.java"
    "$JAVA_HOME/bin/javac" -encoding UTF-8 -cp "$sdk" -d "$out/settings" "$resources" $buttons java/Bridge.java java/Overlay.java \
        java/SettingsPage.java $choices test/Preferences.java test/SettingsPageTest.java
    "$JAVA_HOME/bin/java" -ea -cp "$out/settings:$sdk" io.github.kirklandsig.halo2port.SettingsPageTest
    "$JAVA_HOME/bin/javac" -encoding UTF-8 -cp "$sdk" -d "$out/buttons" "$resources" $buttons \
        test/Preferences.java test/buttons/*.java test/pads/*.java
    "$JAVA_HOME/bin/java" -ea -cp "$out/buttons:$sdk" io.github.kirklandsig.halo2port.ButtonsPageTest
fi
heap_sources="heap_loan.c low_map.c"
clang -std=gnu11 -O2 -Wall -Wextra -Werror -I../../compat/not_x86 test/heap_loan_test.c $heap_sources -o "$out/heap_loan_test"
"$out/heap_loan_test"
python3 test/discs.py "$out/discs"
"$JAVA_HOME/bin/javac" -encoding UTF-8 -d "$out" java/Bridge.java java/GameFiles.java java/Copy.java java/DiscImage.java \
    java/Report.java java/LastRun.java $choices $gamepads \
    test/ButtonChoiceTest.java test/Test.java test/DiscTest.java test/TouchTest.java
clang -shared -fPIC -DPORT_ANDROID_TEST -Wall -Wextra -Werror -I../../compat/not_x86 \
    -I"$JAVA_HOME/include" -I"$JAVA_HOME/include/linux" bridge.c $heap_sources test/game.c \
    ../../link/disc_copy.c ../../link/map_file.c ../../runtime/disc_image.c ../../runtime/disc_files.c -o "$out/libbridge.so"
"$JAVA_HOME/bin/java" -ea -Xcheck:jni -Djava.awt.headless=true -Djava.library.path="$out" \
    -Djava.io.tmpdir="$out" -cp "$out" io.github.kirklandsig.halo2port.Test "$out/discs"

# Compile the controller, overlay and tilt tests separately, each with a stand-in for the native bridge.
# The controller test also has one for the Overlay. The overlay test takes the app's own, and the controller test's stand-ins
# for the bridge, the devices and their events.
if test -f "$sdk"; then
    "$JAVA_HOME/bin/javac" -cp "$sdk" -d "$out/pads" $gamepads java/Pads.java test/pads/*.java
    "$JAVA_HOME/bin/java" -ea -cp "$out/pads:$sdk" io.github.kirklandsig.halo2port.PadsTest
    stand_ins=$(ls test/pads/*.java | grep -v PadsTest)
    "$JAVA_HOME/bin/javac" -cp "$sdk" -d "$out/overlay" $gamepads java/Pads.java java/Overlay.java $stand_ins \
        test/overlay/*.java
    "$JAVA_HOME/bin/java" -ea -cp "$out/overlay:$sdk" io.github.kirklandsig.halo2port.OverlayTest
    "$JAVA_HOME/bin/javac" -cp "$sdk" -d "$out/tilt" java/Tilt.java test/tilt/*.java
    "$JAVA_HOME/bin/java" -ea -cp "$out/tilt:$sdk" io.github.kirklandsig.halo2port.TiltTest
fi
