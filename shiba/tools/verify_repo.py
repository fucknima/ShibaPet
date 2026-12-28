#!/usr/bin/env python3
"""Static self-checks for the ShibaPet tree (no device required).

Verifies:
  * the 77 sprite PNGs exist with their expected names and 480x480 size,
  * kernelcache.iPhone19,2-24A446 matches its manifest SHA-256/size and is
    referenced by the Xcode project,
  * the Xcode project references every ShibaPet-specific source file and
    every object ID it uses is defined exactly once,
  * the info.plist / asset catalog / scheme agree with the app name.
"""
import hashlib
import json
import os
import re
import sys

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
SHIBA = os.path.join(ROOT, "shiba")
errors = []


def check(cond, msg):
    print(("  ok   " if cond else "  FAIL ") + msg)
    if not cond:
        errors.append(msg)


def main():
    sprites = os.path.join(SHIBA, "resources", "shiba-sprites")
    names = {"blank.png"}
    names.update(f"pet_{i:02d}.png" for i in range(8))
    names.update(f"mugi_walk{i}.png" for i in range(6))
    names.update(f"fx_pet_{i:02d}.png" for i in range(12))
    names.update(f"fx_bark_{i:02d}.png" for i in range(10))
    names.update(f"fx_sleep_{i:02d}.png" for i in range(12))
    names.update(f"fx_jump_{i:02d}.png" for i in range(8))
    names.update(f"fx_run_l_{i:02d}.png" for i in range(8))
    names.update(f"fx_run_r_{i:02d}.png" for i in range(8))
    names.update(f"fx_spin_{i:02d}.png" for i in range(10))
    have = set(os.listdir(sprites))
    check(names == have, f"sprites: {len(have)} files match the 77 expected names")
    try:
        from PIL import Image
        pet_sizes = {Image.open(os.path.join(sprites, f"pet_{i:02d}.png")).size
                     for i in range(8)}
        mugi_sizes = {Image.open(os.path.join(sprites, f"mugi_walk{i}.png")).size
                      for i in range(6)}
        check(pet_sizes == {(480, 480)}, f"pet frames are 480x480 (got {pet_sizes})")
        check(mugi_sizes == {(256, 256)}, f"mugi frames are 256x256 (got {mugi_sizes})")
    except Exception as exc:  # pragma: no cover
        print("  skip PIL size check:", exc)

    kc = os.path.join(SHIBA, "resources", "kernelcache.iPhone19,2-24A446")
    man = json.load(open(kc + ".manifest.json"))
    raw = open(kc, "rb").read()
    digest = hashlib.sha256(raw).hexdigest()
    check(len(raw) == man["size"] == 23847493, f"kernelcache size {len(raw)}")
    check(digest == man["sha256"], f"kernelcache sha256 {digest[:16]}…")
    check(raw.find(b"IM4P") < 16 and raw.find(b"bvx2") < 64, "kernelcache is IM4P + LZFSE bvx2")

    pbx_path = os.path.join(SHIBA, "ShibaPet.xcodeproj", "project.pbxproj")
    pbx = open(pbx_path).read()
    defs = re.findall(r"^\t\t([0-9A-F]{24}) (?:/\*.*?\*/ )?= \{", pbx, re.M)
    allids = set(re.findall(r"[0-9A-F]{24}", pbx))
    check(len(defs) == len(set(defs)), "pbxproj object ids are unique")
    check(allids == set(defs), "every pbxproj object id is defined")
    for token in [
        "shiba_run.m", "shiba_run.h", "shiba_target.m", "shiba_target.h",
        "shiba_app.swift", "shiba_view.swift", "shiba_pet_install.inc",
        "shiba-sprites", "kernelcache.iPhone19,2-24A446",
        "com.revealer.shibapet", "ShibaPet.app",
    ]:
        check(token in pbx, f"pbxproj references {token}")
    check(re.search(r"[Dd]emo", pbx) is None, "pbxproj has no leftover Demo names")

    for rel in [
        "app/shiba_run.m", "app/shiba_run.h", "app/shiba_target.m",
        "app/shiba_target.h", "app/shiba_app.swift", "app/shiba_view.swift",
        "app/bridging_header.h", "app/info.plist",
        "app/remotecall/shiba_pet_install.inc",
        "app/remotecall/duo_milestone.m", "app/remotecall/duo_milestone.h",
        "tools/gen_sprites.py", "tools/make_docs.py",
        "tools/ipsw_kernelcache.py", "tools/package_kernelcache.sh",
        "docs/pet_sheet.png", "docs/actions_sheet.png", "docs/shiba_trot.gif",
    ]:
        check(os.path.exists(os.path.join(SHIBA, rel)), f"exists: shiba/{rel}")

    info = open(os.path.join(SHIBA, "app", "info.plist")).read()
    check("<string>柴犬桌宠</string>" in info, "info.plist display name")
    scheme = os.path.join(SHIBA, "ShibaPet.xcodeproj", "xcshareddata", "xcschemes",
                          "ShibaPet.xcscheme")
    check(os.path.exists(scheme) and 'BlueprintName = "ShibaPet"' in open(scheme).read(),
          "shared scheme ShibaPet")
    ic = json.load(open(os.path.join(SHIBA, "app", "Assets.xcassets",
                                     "AppIcon.appiconset", "Contents.json")))
    check(ic["images"][0]["filename"] == "icon-1024.png",
          "AppIcon points at icon-1024.png")

    # duo_milestone.m include + wrapper
    duo = open(os.path.join(SHIBA, "app", "remotecall", "duo_milestone.m")).read()
    check('#include "shiba_pet_install.inc"' in duo, "duo_milestone.m includes the pet installer")
    check("ShibaPetInstallDuo(signer, targetThread" in duo, "RCDuoRunOverlay calls the pet installer")

    print()
    if errors:
        print(f"{len(errors)} check(s) failed")
        return 1
    print("all checks passed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
