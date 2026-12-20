#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
: "${ANDROID_NDK_HOME:?NDK r28c path required}"
: "${PRELOADER_SDK:?Preloader SDK directory required}"
: "${PRELOADER_LIB:?ARM64 preloader library required}"
: "${FMT_INCLUDE:?fmt headers required}"
B="$ANDROID_NDK_HOME/toolchains/llvm/prebuilt/linux-x86_64/bin"
mkdir -p build
"$B/aarch64-linux-android28-clang++" -std=c++20 -O2 -Wall -Wextra -Werror -fPIC -fvisibility=hidden -shared -Wl,--no-undefined -Wl,-soname,libHingePolish.so -Iinclude -I"$PRELOADER_SDK/include" -I"$FMT_INCLUDE" src/android/entry.cpp "$PRELOADER_LIB" -ldl -llog -o build/libHingePolish.so
"$B/llvm-strip" --strip-unneeded build/libHingePolish.so
