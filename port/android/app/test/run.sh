#!/bin/sh
# Test the Android app on the host with a stand-in game.
# Run the API, page, controller, overlay and tilt checks when their SDK files are available.
set -eu
cd "$(dirname "$0")/.."
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
python3 test/manifest.py
if test -z "${JAVA_HOME:-}" || ! test -x "$JAVA_HOME/bin/javac" || ! test -f "$JAVA_HOME/include/jni.h"; then
    echo "Set JAVA_HOME to the JDK 21 folder and export it. On Ubuntu 24.04 install openjdk-21-jdk." >&2
    exit 1
fi
"$JAVA_HOME/bin/javac" -d "$out/wifi" java/SystemLink.java test/wifi/*.java
"$JAVA_HOME/bin/java" -ea -cp "$out/wifi" io.github.kirklandsig.halo2port.SystemLinkTest
platform="${ANDROID_HOME:-}/platforms/android-35"
sdk="$platform/android.jar"
# The gamepads, their buttons and the touch controls with their layout, which most of the tests below need.
gamepads="java/Pad.java java/Slots.java java/Pushes.java java/PadList.java java/Touch.java java/TouchLayout.java
    java/ButtonChoice.java java/ConsoleButton.java"
# What is drawn of the touch controls: in play, and on the page that arranges them.
drawn="java/TouchPicture.java java/Overlay.java java/ArrangeView.java"
# The player's choices on the settings page.
choices="java/PictureChoice.java java/LanguageChoice.java java/ShadingChoice.java java/ModelDetailChoice.java java/SecondCoreChoice.java
    java/ChipCornersChoice.java java/DirectWindowChoice.java java/ControllerChoice.java java/TouchChoice.java java/TiltChoice.java"
if test -f "$platform/data/api-versions.xml"; then
    if ! test -f "$sdk" || ! test -x "$ANDROID_HOME/build-tools/35.0.1/aapt2"; then
        echo "The page tests need android.jar from Android platform 35 and Build Tools 35.0.1 under ANDROID_HOME." >&2
        exit 1
    fi
    python3 test/api.py "$out"
    # Check Settings against the SDK, then use both pages with stand-ins for the windows and controller.
    resources="$out/io/github/kirklandsig/halo2port/R.java"
    buttons="$gamepads java/Pads.java java/ButtonsPage.java"
    "$JAVA_HOME/bin/javac" -encoding UTF-8 -cp "$sdk" -d "$out/settings" "$resources" $buttons java/Bridge.java $drawn \
        java/ArrangePage.java java/SettingsPage.java $choices test/Preferences.java test/SettingsPageTest.java
    "$JAVA_HOME/bin/java" -ea -cp "$out/settings:$sdk" io.github.kirklandsig.halo2port.SettingsPageTest
    "$JAVA_HOME/bin/javac" -encoding UTF-8 -cp "$out/settings:$sdk" -d "$out/buttons" $buttons java/SettingsPage.java \
        test/buttons/*.java test/pads/*.java test/settings/*.java test/tilt/Sensor.java test/tilt/SensorManager.java
    "$JAVA_HOME/bin/java" -ea -cp "$out/buttons:$out/settings:$sdk" io.github.kirklandsig.halo2port.ButtonsPageTest
    "$JAVA_HOME/bin/java" -ea -cp "$out/buttons:$out/settings:$sdk" io.github.kirklandsig.halo2port.SettingsDialogTest
else
    echo "Not run: API, Settings and Controller buttons need platforms/android-35/data/api-versions.xml under ANDROID_HOME."
fi
# Run the phone's network code natively. No system socket or interface lookup reaches the host.
online=../../online
clang -std=gnu11 -O2 -Wall -Wextra -Werror -D__ANDROID__ -DPORT_ONLINE_NATIVE -pthread \
    -Wl,--wrap=socket,--wrap=bind,--wrap=close,--wrap=sendmsg,--wrap=recvmsg \
    -Wl,--wrap=getifaddrs,--wrap=freeifaddrs,--wrap=if_nametoindex,--wrap=clock_gettime,--wrap=atexit \
    test/system_link_test.c "$online/online_host.c" \
    "$online/online_host_posix.c" "$online/online_host_cards.c" "$online/online_host_lag.c" \
    "$online/online_host_trace.c" -o "$out/system_link_test"
"$out/system_link_test"
heap_sources="heap_loan.c low_map.c"
clang -std=gnu11 -O2 -Wall -Wextra -Werror -I../../compat/not_x86 test/heap_loan_test.c $heap_sources -o "$out/heap_loan_test"
"$out/heap_loan_test"
python3 test/discs.py "$out/discs"
"$JAVA_HOME/bin/javac" -encoding UTF-8 -d "$out" java/Bridge.java java/GameFiles.java java/Copy.java java/DiscImage.java \
    java/Report.java java/LastRun.java $choices $gamepads \
    test/ButtonChoiceTest.java test/LanguageChoiceTest.java test/Test.java test/DiscTest.java test/TouchTest.java \
    test/TouchLayoutTest.java
"$JAVA_HOME/bin/java" -ea -cp "$out" io.github.kirklandsig.halo2port.LanguageChoiceTest
clang -shared -fPIC -DPORT_ANDROID_TEST -Wall -Wextra -Werror -I../../compat/not_x86 \
    -I"$JAVA_HOME/include" -I"$JAVA_HOME/include/linux" bridge.c $heap_sources test/game.c \
    ../../link/disc_copy.c ../../link/map_file.c ../../runtime/disc_image.c ../../runtime/disc_files.c -o "$out/libbridge.so"
"$JAVA_HOME/bin/java" -ea -Xcheck:jni -Djava.awt.headless=true -Djava.library.path="$out" \
    -Djava.io.tmpdir="$out" -cp "$out" io.github.kirklandsig.halo2port.Test "$out/discs"

# Compile the controller, overlay and tilt tests separately. Each uses a stand-in for the native bridge.
# PadsTest.java also defines a stand-in for Overlay. Leave that file out of the overlay and button arrangement tests
# so they use the app's Overlay. They still use the controller test's stand-ins for the bridge, devices and events.
if test -f "$sdk"; then
    "$JAVA_HOME/bin/javac" -cp "$sdk" -d "$out/pads" $gamepads java/Pads.java test/pads/*.java
    "$JAVA_HOME/bin/java" -ea -cp "$out/pads:$sdk" io.github.kirklandsig.halo2port.PadsTest
    stand_ins=$(ls test/pads/*.java | grep -v PadsTest)
    "$JAVA_HOME/bin/javac" -cp "$sdk" -d "$out/overlay" $gamepads java/Pads.java $drawn java/PictureChoice.java \
        $stand_ins test/overlay/*.java
    "$JAVA_HOME/bin/java" -ea -cp "$out/overlay:$sdk" io.github.kirklandsig.halo2port.OverlayTest
    "$JAVA_HOME/bin/java" -ea -cp "$out/overlay:$sdk" io.github.kirklandsig.halo2port.ArrangeTest
    "$JAVA_HOME/bin/javac" -cp "$sdk" -d "$out/tilt" java/Tilt.java test/tilt/*.java
    "$JAVA_HOME/bin/java" -ea -cp "$out/tilt:$sdk" io.github.kirklandsig.halo2port.TiltTest
else
    echo "Not run: gamepads, overlay, arrangement and tilt need platforms/android-35/android.jar under ANDROID_HOME."
fi
# Search orders of the players' steps with the app's gamepads and controls and the port's own input code.
python3 -B ../../runtime/input_test_search.py
