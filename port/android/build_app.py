#!/usr/bin/env python3
"""Package the Android game library using the SDK command line tools."""

import argparse
import hashlib
import os
from pathlib import Path
import subprocess
import sys
import tempfile
from zipfile import ZipFile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.dont_write_bytecode = True
sys.path.append(str(ROOT / "port/compat/not_x86"))
import link
import made_of

APP = HERE / "app"
BRIDGE = [APP / name for name in ("bridge.c", "heap_loan.c", "low_map.c", "driver.c")]
# The app looks at a disc image with the game's own reader, before the game starts.
DISC_READER = [ROOT / "port" / name for name in
               ("link/disc_copy.c", "link/map_file.c", "runtime/disc_image.c", "runtime/disc_files.c")]
# zipalign takes the native library alignment in KiB and the other files' alignment in bytes.
APK_ALIGNMENT = ["-P", str(link.PAGE_BYTES // 1024), "4"]
NATIVE_LIB_DIR = "lib/arm64-v8a/"


def parse_options(parser):
    """Read the build options."""
    parser.add_argument("out", type=Path, help="build directory outside the repository")
    parser.add_argument("--sdk", type=Path, default=os.getenv("ANDROID_HOME"))
    parser.add_argument("--jdk", type=Path, default=os.getenv("JAVA_HOME"))
    parser.add_argument("--ndk", type=Path, default=os.getenv("NDK"))
    parser.add_argument("--library", type=Path, default=ROOT / "build/port/arm64-android/libgame.so")
    parser.add_argument("--decoder", type=Path, metavar="FOLDER", help="output of film_decoder_build.sh android")
    parser.add_argument("--key", type=Path, help="your own keystore, for a package that others install")
    parser.add_argument("--password", type=Path, help="file with the keystore's password (else apksigner asks for it)")
    args = parser.parse_args()
    if not args.sdk or not args.jdk:
        parser.error("give --sdk and --jdk or set ANDROID_HOME and JAVA_HOME")
    return args


class BuildTools:
    """Paths to the Android and Java tools used to build the app."""

    def __init__(self, args):
        """Locate the SDK tools, Android platform, native compiler and JDK."""
        self.sdk = args.sdk.resolve()
        self.bin = self.sdk / "build-tools/35.0.1"
        self.platform = self.sdk / "platforms/android-35/android.jar"
        ndk = (args.ndk or self.sdk / "ndk/27.3.13750724").resolve()
        self.cc = ndk / "toolchains/llvm/prebuilt/linux-x86_64/bin/clang"
        self.jdk = args.jdk.resolve()

    def make_runner(self, out):
        """Return a command runner that uses the chosen SDK and JDK in the output directory."""
        # These tools consume local files only. No SDK manager, daemon or update check.
        env = dict(os.environ, JAVA_HOME=str(self.jdk), ANDROID_HOME=str(self.sdk), ANDROID_USER_HOME=str(out),
                   PATH=str(self.jdk / "bin") + os.pathsep + os.environ["PATH"])

        def run(*command):
            """Run one command and stop the build on failure."""
            subprocess.run(command, check=True, env=env, cwd=out)

        return run


def identify_build(parser, cc, game, decoder_dir):
    """Check the libraries and return the build ID and decoder files to package."""
    link.check(cc, game)
    # The version name identifies the game library, optional decoder, app files outside test and DISC_READER files.
    # It leaves out headers outside the app folder.
    digest = hashlib.sha256(game.read_bytes())
    decoder = []
    if decoder_dir:
        util = decoder_dir / "libavutil.so"
        codec = decoder_dir / "libavcodec.so"
        decoder = [util, codec, decoder_dir / "film-decoder.txt", decoder_dir / "film-decoder-licence.txt"]
        for file in decoder:
            if not file.is_file() or not file.stat().st_size:
                parser.error("missing or empty decoder file: %s" % file)
            digest.update(file.read_bytes())
        link.check(cc, util)
        link.check(cc, codec, {util.name: util})
    else:
        print("No decoder supplied. Music and films are left out.", flush=True)
    for source in [*sorted(APP.rglob("*")), *DISC_READER]:
        if source in DISC_READER or source.is_file() and "test" not in source.relative_to(APP).parts:
            digest.update(source.read_bytes())
    return digest.hexdigest()[:12], decoder


def build_bridge(run, cc, temp, game):
    """Build the JNI bridge and check its imports against the game and Android."""
    bridge = temp / "libbridge.so"
    run(cc, "--target=aarch64-linux-android" + link.MIN_API, "-O2", "-Wall", "-Wextra", "-Werror", "-fPIC",
        "-shared", "-Wl,-z,defs,-z,max-page-size=%d" % link.PAGE_BYTES, "-I", HERE.parent / "compat/not_x86",
        *BRIDGE, *DISC_READER, game, "-landroid", "-lvulkan", "-o", bridge)
    link.check(cc, bridge, {"libgame.so": game})
    return bridge


def link_resources(run, tools, temp, build):
    """Build the resource APK and generate R.java for the Java compiler."""
    resources = temp / "resources.zip"
    base = temp / "base.apk"
    run(tools.bin / "aapt2", "compile", "--dir", APP / "res", "-o", resources)
    run(tools.bin / "aapt2", "link", "-I", tools.platform, "--manifest", APP / "AndroidManifest.xml",
        "--version-name", "1." + build, "--java", temp, "-o", base, resources)
    return base


def compile_java(run, tools, temp):
    """Compile the app and generated Java sources into classes.dex."""
    classes = temp / "classes"
    classes.mkdir()
    boot = os.pathsep.join(map(str, [tools.platform, tools.bin / "core-lambda-stubs.jar"]))
    run(tools.jdk / "bin/javac", "-source", "8", "-target", "8", "-bootclasspath", boot, "-encoding", "UTF-8",
        "-d", classes, *sorted((APP / "java").glob("*.java")), *temp.rglob("R.java"))
    run(tools.bin / "d8", "--min-api", link.MIN_API, "--lib", tools.platform, "--output", temp,
        *sorted(classes.rglob("*.class")))


def add_code(base, temp, game, bridge, decoder):
    """Add the compiled Java code, native libraries and any decoder notices to the resource APK."""
    with ZipFile(base, "a") as package:
        package.write(temp / "classes.dex", "classes.dex")
        package.write(game, NATIVE_LIB_DIR + "libgame.so")
        package.write(bridge, NATIVE_LIB_DIR + "libbridge.so")
        for file in decoder:
            folder = NATIVE_LIB_DIR if file.suffix == ".so" else "assets/"
            package.write(file, folder + file.name)


def align_and_sign(run, tools, args, base, apk):
    """Align the APK and sign it with the supplied key or the build directory's test key."""
    aligned = base.with_name("aligned.apk")
    run(tools.bin / "zipalign", *APK_ALIGNMENT, base, aligned)

    # Reuse the test key so later builds can update an installed app.
    key = args.key.resolve() if args.key else args.out / "test.p12"
    password = ["--ks-pass", "pass:android"]
    if args.key:
        password = ["--ks-pass", "file:%s" % args.password.resolve()] if args.password else []
    if not args.key and not key.exists():
        run(tools.jdk / "bin/keytool", "-genkeypair", "-keystore", key, "-storepass", "android",
            "-alias", "test", "-keyalg", "RSA", "-validity", "10000", "-dname", "CN=Local test")
    run(tools.bin / "apksigner", "sign", "--ks", key, *password, "--v4-signing-enabled", "false",
        "--out", apk, aligned)


def verify_apk(run, tools, apk):
    """Check the signed APK's alignment and signature and print its manifest details."""
    run(tools.bin / "zipalign", "-c", *APK_ALIGNMENT, apk)
    run(tools.bin / "apksigner", "verify", "--verbose", apk)
    run(tools.bin / "aapt2", "dump", "badging", apk)


def main():
    """Build and verify the Android app, then print the signed APK's path."""
    parser = argparse.ArgumentParser(description=__doc__)
    args = parse_options(parser)
    game = args.library.resolve()
    # The bridge is compiled from the tree. An older library may lay out the records that its calls pass in another way.
    made_of.require_current(game.parent, "python3 port/compat/not_x86/link_arm.py --arm64 --app --android NDK --tag " + game.parent.name)
    args.out = args.out.resolve()
    if args.out == ROOT or ROOT in args.out.parents:
        parser.error("choose a build directory outside the repository")
    tools = BuildTools(args)
    build, decoder = identify_build(parser, tools.cc, game, args.decoder)
    args.out.mkdir(parents=True, exist_ok=True)
    run = tools.make_runner(args.out)

    apk = args.out / "halo2.apk"
    with tempfile.TemporaryDirectory(dir=args.out) as work:
        temp = Path(work)
        bridge = build_bridge(run, tools.cc, temp, game)
        base = link_resources(run, tools, temp, build)
        compile_java(run, tools, temp)
        add_code(base, temp, game, bridge, decoder)
        align_and_sign(run, tools, args, base, apk)
    verify_apk(run, tools, apk)
    print(apk)


if __name__ == "__main__":
    main()
