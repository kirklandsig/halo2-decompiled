# Building the app

From the repository root on Linux, set the paths to your SDK and JDK.

    export ANDROID_HOME=/path/to/sdk
    export JAVA_HOME=/path/to/jdk-21
    export NDK="$ANDROID_HOME/ndk/27.3.13750724"

Use the [64-bit ARM prerequisites](../../compat/not_x86/docs/arm64.md)
and the PC's LLVM 18. The first command supplies the order and names of
the objects. Skip it if the PC link is current. No PC game needs to run.

    python3 port/link.py --game-opt 2 --port-opt 3 --reuse
    python3 port/compat/not_x86/link_arm.py --arm64 --app --android "$NDK"

Use `--pc TAG` for another PC link. After a change to host code alone,
`--keep-game` reuses the Android game objects. Rebuild after changes to
shared headers. The game's four-byte addresses still come from the PC's
compiler. Android reserves register x18, so these objects have their own
folder. The NDK compiles the native C and links both parts against Bionic.
The link checks the imports against the libraries for API 30 and checks
the load segments. No shared C++ runtime is needed.

Keep `image.elf` with the build for debugging. The game image inside
`libgame.so` moves on each load as needed. Subtract the logged slide
from a game instruction address before looking it up in `image.elf`.

## Build and install the app

Use the [exported paths](../README.md#build) above with platform 35, build-tools 35.0.1,
NDK r27d and JDK 21. Use a build folder outside the repository. With USB debugging enabled on the phone
and the SDK platform tools installed, run

    out="$HOME/halo2-android"
    python3 port/android/build_app.py "$out"
    "$ANDROID_HOME/platform-tools/adb" install -r "$out/halo2.apk"

The packager prints the path to `halo2.apk`. A successful install prints `Success`.
Or copy the APK to the phone and open it with the system installer.
Keep `test.p12` in the build folder to install later tries over this one.
Its password is public. For distribution use your own keystore with
`--key FILE`. The signer prompts for its password, or reads it from the
file given with `--password FILE`. Android requires the
same signing key for updates.

The script also accepts `--sdk DIR --jdk DIR --ndk DIR` and `--library FILE`
(default `build/port/arm64-android/libgame.so`). It builds the JNI bridge
against that library, checks the native libraries and their imports, packages
only `arm64-v8a`, aligns for 16 KB pages, signs, verifies and reads the
manifest back. The minimum API is 30 and the target is 35. The version
name identifies the game library, app sources and any decoder files.
Generated Java and intermediates stay in a temporary build folder.

## Music and films

Without `--decoder` the app has sound effects alone. To include music and
films, export `NDK` and use a checked FFmpeg release archive (tested with
8.1.4). Give the script a new or empty work folder.

    sh port/library/film_decoder_build.sh android ffmpeg-8.1.4.tar.xz build/ffmpeg build/decoder
    python3 port/android/build_app.py "$out" --decoder build/decoder

**Licences** on the first page shows the port's licence and source address.
With the decoder it also shows the build note and the LGPL 2.1 text.
To replace FFmpeg, rebuild the [public port](https://github.com/kirklandsig/halo2-decompiled)
with `--decoder FOLDER` pointing to your own compatible arm64-v8a build.
Supply `libavcodec.so`, `libavutil.so`, `film-decoder.txt` and
`film-decoder-licence.txt` under those names. Sign and install as above.
Keep the same signing key to update in place.
