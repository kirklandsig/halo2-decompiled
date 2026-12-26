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

sys.dont_write_bytecode = True
import link

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
APP = HERE / "app"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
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
    out = args.out.resolve()
    if out == ROOT or ROOT in out.parents:
        parser.error("choose a build directory outside the repository")
    out.mkdir(parents=True, exist_ok=True)
    sdk = args.sdk.resolve()
    tools = sdk / "build-tools/35.0.1"
    platform = sdk / "platforms/android-35/android.jar"
    ndk = (args.ndk or sdk / "ndk/27.3.13750724").resolve()
    cc = ndk / "toolchains/llvm/prebuilt/linux-x86_64/bin/clang"
    jdk = args.jdk.resolve()
    game = args.library.resolve()
    link.check(cc, game)

    # The version name identifies the game library, optional decoder and app sources.
    digest = hashlib.sha256(game.read_bytes())
    decoder = []
    if args.decoder:
        util = args.decoder / "libavutil.so"
        codec = args.decoder / "libavcodec.so"
        decoder = [util, codec, args.decoder / "film-decoder.txt", args.decoder / "film-decoder-licence.txt"]
        for file in decoder:
            if not file.is_file() or not file.stat().st_size:
                parser.error("missing or empty decoder file: %s" % file)
            digest.update(file.read_bytes())
        link.check(cc, util)
        link.check(cc, codec, {util.name: util})
    else:
        print("No decoder supplied. Music and films are left out.", flush=True)
    for source in sorted(APP.rglob("*")):
        if source.is_file() and "test" not in source.relative_to(APP).parts:
            digest.update(source.read_bytes())
    build = digest.hexdigest()[:12]
    # These tools consume local files only. No SDK manager, daemon or update check.
    env = dict(os.environ, JAVA_HOME=str(jdk), ANDROID_HOME=str(sdk), ANDROID_USER_HOME=str(out),
               PATH=str(jdk / "bin") + os.pathsep + os.environ["PATH"])

    def run(*command):
        subprocess.run(command, check=True, env=env, cwd=out)

    apk = out / "halo2.apk"
    with tempfile.TemporaryDirectory(dir=out) as work:
        temp = Path(work)
        bridge = temp / "libbridge.so"
        run(cc, "--target=aarch64-linux-android30", "-O2", "-Wall", "-Wextra", "-Werror", "-fPIC",
            "-shared", "-Wl,-z,defs,-z,max-page-size=16384", "-I", HERE.parent / "compat/not_x86",
            APP / "bridge.c", APP / "driver.c", game, "-landroid", "-lvulkan", "-o", bridge)
        link.check(cc, bridge, {"libgame.so": game})

        # Linking the resources also generates R.java for the Java compiler.
        resources = temp / "resources.zip"
        base = temp / "base.apk"
        run(tools / "aapt2", "compile", "--dir", APP / "res", "-o", resources)
        run(tools / "aapt2", "link", "-I", platform, "--manifest", APP / "AndroidManifest.xml",
            "--version-name", "1." + build, "--java", temp, "-o", base, resources)
        classes = temp / "classes"
        classes.mkdir()
        boot = os.pathsep.join(map(str, [platform, tools / "core-lambda-stubs.jar"]))
        run(jdk / "bin/javac", "-source", "8", "-target", "8", "-bootclasspath", boot, "-encoding", "UTF-8",
            "-d", classes, *sorted((APP / "java").glob("*.java")), *temp.rglob("R.java"))
        run(tools / "d8", "--min-api", "30", "--lib", platform, "--output", temp, *sorted(classes.rglob("*.class")))

        # Add the compiled Java code and native libraries to the resource APK.
        with ZipFile(base, "a") as package:
            package.write(temp / "classes.dex", "classes.dex")
            package.write(game, "lib/arm64-v8a/libgame.so")
            package.write(bridge, "lib/arm64-v8a/libbridge.so")
            for file in decoder:
                folder = "lib/arm64-v8a/" if file.suffix == ".so" else "assets/"
                package.write(file, folder + file.name)
        aligned = temp / "aligned.apk"
        run(tools / "zipalign", "-P", "16", "4", base, aligned)

        # Without a supplied key, reuse the test key in the build directory.
        key = args.key.resolve() if args.key else out / "test.p12"
        password = ["--ks-pass", "pass:android"]
        if args.key:
            password = ["--ks-pass", "file:%s" % args.password.resolve()] if args.password else []
        if not args.key and not key.exists():
            run(jdk / "bin/keytool", "-genkeypair", "-keystore", key, "-storepass", "android",
                "-alias", "test", "-keyalg", "RSA", "-validity", "10000", "-dname", "CN=Local test")
        run(tools / "apksigner", "sign", "--ks", key, *password, "--v4-signing-enabled", "false",
            "--out", apk, aligned)
    run(tools / "zipalign", "-c", "-P", "16", "4", apk)
    run(tools / "apksigner", "verify", "--verbose", apk)
    run(tools / "aapt2", "dump", "badging", apk)
    print(apk)


if __name__ == "__main__":
    main()
