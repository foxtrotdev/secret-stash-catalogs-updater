#!/usr/bin/env bash
set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
SSCU="$(cd "$HERE/.." && pwd)"
ROOT="${OO_PS4_TOOLCHAIN:-/tmp/oo/OpenOrbis/PS4Toolchain}"
BUILD="$HERE/build"
PDIR="$(basename "$HERE")"
TITLE="Secret Stash Catalogs Updater"
VERSION="24.01"
TITLE_ID="SSCU00001"
CONTENT_ID="IV0000-SSCU00001_00-SSCU000000000001"
CC="${CC:-clang}"
CCX="${CCX:-clang++}"
if [ -z "${LD:-}" ]; then
    if command -v ld.lld >/dev/null 2>&1; then
        LD="$(command -v ld.lld)"
    elif [ -x /opt/homebrew/opt/lld/bin/ld.lld ]; then
        LD="/opt/homebrew/opt/lld/bin/ld.lld"
    else
        LD="ld.lld"
    fi
fi
if [ "$(uname -s)" = "Darwin" ]; then
    HOST_BIN="$ROOT/bin/macos"
    CREATE_FSELF="$HOST_BIN/create-fself-macos"
else
    HOST_BIN="$ROOT/bin/linux"
    CREATE_FSELF="$HOST_BIN/create-fself"
fi
PKGTOOL="$HOST_BIN/PkgTool.Core"
CREATE_GP4="$HOST_BIN/create-gp4"

rm -rf "$BUILD"
mkdir -p "$BUILD/sce_sys/about" "$BUILD/sce_module" "$BUILD/assets/fonts"

cp "$ROOT/samples/hello_world/sce_sys/about/right.sprx" "$BUILD/sce_sys/about/right.sprx"
cp "$ROOT/samples/hello_world/sce_module/libc.prx" "$BUILD/sce_module/libc.prx"
cp "$ROOT/samples/hello_world/sce_module/libSceFios2.prx" "$BUILD/sce_module/libSceFios2.prx"
cp "$HERE/assets/fonts/Gontserrat-Regular.ttf" "$BUILD/assets/fonts/Gontserrat-Regular.ttf"
cp "$HERE/assets/fonts/OFL.txt" "$BUILD/assets/fonts/OFL.txt"

cp "$HERE/assets/icon0.png" "$BUILD/sce_sys/icon0.png"

CFLAGS="--target=x86_64-pc-freebsd12-elf -fPIC -funwind-tables -c -isysroot $ROOT -isystem $ROOT/include -O2 -DNDEBUG -ffile-prefix-map=$SSCU=/sscu -ffile-prefix-map=$ROOT=/toolchain"
CXXFLAGS="$CFLAGS -isystem $ROOT/include/c++/v1 -DGRAPHICS_USES_FONT"
LDFLAGS="-m elf_x86_64 -pie --script $ROOT/link.x --eh-frame-hdr -L$ROOT/lib -lc -lkernel -lc++ -lSceMsgDialog -lSceCommonDialog -lSceSysmodule -lSceNet -lSceSsl -lSceHttp -lSceAppInstUtil -lSceVideoOut -lSceFreeType -lScePad -lSceUserService $ROOT/lib/crt1.o"

"$CC" $CFLAGS -o "$BUILD/sscu_core.o" "$HERE/src/sscu_core.c"
"$CC" $CFLAGS -o "$BUILD/phone_server.o" "$HERE/src/phone_server.c"
"$CC" $CFLAGS -o "$BUILD/qrcodegen.o" "$HERE/src/qrcodegen.c"
"$CCX" $CXXFLAGS -o "$BUILD/main.o" "$HERE/src/main.cpp"
"$CCX" $CXXFLAGS -o "$BUILD/graphics.o" "$HERE/src/graphics.cpp"
"$CCX" $CXXFLAGS -o "$BUILD/controller.o" "$HERE/src/controller.cpp"
"$CCX" $CXXFLAGS -o "$BUILD/packages.o" "$HERE/src/packages.cpp"
"$LD" "$BUILD/sscu_core.o" "$BUILD/phone_server.o" "$BUILD/qrcodegen.o" "$BUILD/main.o" "$BUILD/graphics.o" "$BUILD/controller.o" "$BUILD/packages.o" -o "$BUILD/sscu.elf" $LDFLAGS
(cd "$BUILD" && "$CREATE_FSELF" -in=sscu.elf -out=sscu.oelf --eboot eboot.bin --paid 0x3800000000000011)

# Leak guard: fail if compiled binaries embed local build paths or secrets.
LEAK_RE='/Users/|/private/var|myprojects|secretstash_updater|ghp_|github_pat_'
if grep -aqE "$LEAK_RE" "$BUILD/eboot.bin" "$BUILD/sscu.oelf" "$BUILD/sscu.elf" 2>/dev/null; then
    echo "ERROR: leak guard: build output contains local paths/secrets:" >&2
    grep -aoE "$LEAK_RE" "$BUILD/eboot.bin" "$BUILD/sscu.oelf" "$BUILD/sscu.elf" 2>/dev/null | sort -u | head -10 >&2
    exit 1
fi

"$PKGTOOL" sfo_new "$BUILD/sce_sys/param.sfo"
"$PKGTOOL" sfo_setentry "$BUILD/sce_sys/param.sfo" APP_TYPE --type Integer --maxsize 4 --value 1
"$PKGTOOL" sfo_setentry "$BUILD/sce_sys/param.sfo" APP_VER --type Utf8 --maxsize 8 --value "$VERSION"
"$PKGTOOL" sfo_setentry "$BUILD/sce_sys/param.sfo" ATTRIBUTE --type Integer --maxsize 4 --value 0
"$PKGTOOL" sfo_setentry "$BUILD/sce_sys/param.sfo" CATEGORY --type Utf8 --maxsize 4 --value gd
"$PKGTOOL" sfo_setentry "$BUILD/sce_sys/param.sfo" CONTENT_ID --type Utf8 --maxsize 48 --value "$CONTENT_ID"
"$PKGTOOL" sfo_setentry "$BUILD/sce_sys/param.sfo" DOWNLOAD_DATA_SIZE --type Integer --maxsize 4 --value 0
"$PKGTOOL" sfo_setentry "$BUILD/sce_sys/param.sfo" SYSTEM_VER --type Integer --maxsize 4 --value 0
"$PKGTOOL" sfo_setentry "$BUILD/sce_sys/param.sfo" TITLE --type Utf8 --maxsize 128 --value "$TITLE"
"$PKGTOOL" sfo_setentry "$BUILD/sce_sys/param.sfo" TITLE_ID --type Utf8 --maxsize 12 --value "$TITLE_ID"
"$PKGTOOL" sfo_setentry "$BUILD/sce_sys/param.sfo" VERSION --type Utf8 --maxsize 8 --value "$VERSION"

cd "$BUILD"
FILES="eboot.bin sce_sys/about/right.sprx sce_sys/param.sfo sce_sys/icon0.png sce_module/libc.prx sce_module/libSceFios2.prx assets/fonts/Gontserrat-Regular.ttf assets/fonts/OFL.txt"
"$CREATE_GP4" -out pkg.gp4 --content-id="$CONTENT_ID" --files "$FILES"
"$PKGTOOL" pkg_build pkg.gp4 .
PKG_FILE="$(ls "$BUILD"/*.pkg | head -n 1)"
cp "$PKG_FILE" "$BUILD/SecretStashCatalogsUpdater.pkg"
mkdir -p "$SSCU/out/portable-ps4"
cp "$PKG_FILE" "$SSCU/out/portable-ps4/SecretStashCatalogsUpdater.pkg"
ls -la "$PKG_FILE" "$BUILD/SecretStashCatalogsUpdater.pkg" "$SSCU/out/portable-ps4/SecretStashCatalogsUpdater.pkg"
if command -v shasum >/dev/null 2>&1; then
    shasum -a 256 "$BUILD/SecretStashCatalogsUpdater.pkg"
else
    sha256sum "$BUILD/SecretStashCatalogsUpdater.pkg"
fi
