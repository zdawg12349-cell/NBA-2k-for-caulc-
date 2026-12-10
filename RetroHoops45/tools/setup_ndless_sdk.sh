#!/bin/bash
# =============================================================================
# RetroHoops45 - reproducible Ndless SDK setup
#
# Builds the official Ndless SDK (https://github.com/ndless-nspire/Ndless) at
# $NDLESS_SDK (default /opt/ndless-sdk) for the TI-Nspire CX II.
#
# Two modes:
#   ./setup_ndless_sdk.sh            (default "ubuntu" mode)
#       Uses the distribution's Arm GNU toolchain packages
#       (gcc-arm-none-eabi, libnewlib-arm-none-eabi,
#       libstdc++-arm-none-eabi-newlib) and builds the SDK's own pieces
#       (crt0/ldscript, libsyscalls, libndls, nspire-io, zlib, genzehn,
#       zehn_loader) from the official Ndless sources.
#       Because the distro newlib is not configured exactly like the one built
#       by Ndless' build_toolchain.sh, two small compatibility steps are done:
#         1. libsyscalls gets -DPATH_MAX=1024 (the distro's GCC limits.h does
#            not chain to newlib's limits.h).
#         2. A copy of newlib's libc.a is made at
#            $NDLESS_SDK/toolchain/newlib-compat/libc.a with newlib's own
#            malloc/abort objects removed (= official -DMALLOC_PROVIDED
#            -DABORT_PROVIDED configuration; Ndless provides these through
#            OS syscalls) plus empty _init/_fini (newlib's register_fini
#            calls _fini, Ndless' crt0 runs C++ ctors itself).
#       The RetroHoops45 Makefile automatically links with that libc.a.
#
#   ./setup_ndless_sdk.sh official
#       Runs the SDK's own toolchain/build_toolchain.sh (downloads and builds
#       binutils 2.44, GCC 14.2, newlib 4.5 - takes ~1 hour and needs
#       ftp.gnu.org / sourceware.org access), then builds the SDK.
#
# Requirements (Debian/Ubuntu/ChromeOS-Linux):
#   sudo apt-get install git build-essential php-cli libboost-program-options-dev \
#        zlib1g-dev libgmp-dev libmpfr-dev libmpc-dev texinfo
#   ubuntu mode additionally:
#   sudo apt-get install gcc-arm-none-eabi libnewlib-arm-none-eabi libstdc++-arm-none-eabi-newlib
# =============================================================================
set -euo pipefail

MODE="${1:-ubuntu}"
NDLESS_SDK="${NDLESS_SDK:-/opt/ndless-sdk}"
WORK="${WORK:-$(mktemp -d)}"
NDLESS_REPO="https://github.com/ndless-nspire/Ndless.git"

echo "[setup] mode=$MODE sdk=$NDLESS_SDK work=$WORK"

if [ ! -d "$WORK/Ndless" ]; then
    git clone --depth 1 "$NDLESS_REPO" "$WORK/Ndless"
fi
( cd "$WORK/Ndless" && git submodule update --init --depth 1 \
      ndless-sdk/thirdparty/nspire-io ndless-sdk/thirdparty/zlib )

rm -rf "$NDLESS_SDK"
mkdir -p "$(dirname "$NDLESS_SDK")"
cp -r "$WORK/Ndless/ndless-sdk" "$NDLESS_SDK"
cd "$NDLESS_SDK"

if [ "$MODE" = "official" ]; then
    ( cd toolchain && ./build_toolchain.sh )
    export PATH="$NDLESS_SDK/toolchain/install/bin:$NDLESS_SDK/bin:$PATH"
    make
    echo "[setup] done (official toolchain). Add $NDLESS_SDK/bin and $NDLESS_SDK/toolchain/install/bin to PATH"
    exit 0
fi

# ---------------------------------------------------------------- ubuntu mode
command -v arm-none-eabi-gcc >/dev/null || { echo "arm-none-eabi-gcc missing"; exit 1; }
export _NDLESS_TOOLCHAIN_PATH="$(dirname "$(command -v arm-none-eabi-gcc)")"
export PATH="$NDLESS_SDK/bin:$PATH"

# 1. libsyscalls: PATH_MAX
sed -i 's/^CXXFLAGS := -mcpu=arm926ej-s/CXXFLAGS := -DPATH_MAX=1024 -mcpu=arm926ej-s/' libsyscalls/Makefile

make -C libsyscalls
make -C libndls
make -C thirdparty nspireio zlib
make -C tools/genzehn
make -C tools/zehn_loader
make -C system

# 2. newlib compatibility archive
MULTIDIR="$(arm-none-eabi-gcc -mcpu=arm926ej-s -print-multi-directory)"
SYSLIBC="$(arm-none-eabi-gcc -mcpu=arm926ej-s -print-file-name=libc.a)"
C="$NDLESS_SDK/toolchain/newlib-compat"
rm -rf "$C"; mkdir -p "$C/work"
cp "$SYSLIBC" "$C/libc.a"
for o in mallocr freer reallocr callocr cfreer malignr vallocr pvallocr msizer \
         mallinfor mallstatsr malloptr malloc malign valloc msize mstats mtrim \
         abort sbrkr syssbrk; do
    arm-none-eabi-ar d "$C/libc.a" "libc_a-$o.o" 2>/dev/null || true
done
cat > "$C/work/ndless_initfini.c" <<'EOF'
void _init(void) {}
void _fini(void) {}
EOF
arm-none-eabi-gcc -mcpu=arm926ej-s -O2 -c "$C/work/ndless_initfini.c" -o "$C/work/libc_a-ndless_initfini.o"
arm-none-eabi-ar rs "$C/libc.a" "$C/work/libc_a-ndless_initfini.o"
rm -rf "$C/work"

echo "[setup] multilib dir: $MULTIDIR"
echo "[setup] done. Build RetroHoops45 with:  make NDLESS_SDK=$NDLESS_SDK"
