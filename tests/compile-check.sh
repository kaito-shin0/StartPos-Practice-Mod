#!/bin/bash
# Syntax-checks the mod's sources against the real Geode SDK, using the same
# compiler family and C++23 standard as the Android build. Not part of the mod.
D=~/.cache/freecode-deps
PROJ="$(cd "$(dirname "$0")/.." && pwd)"
CXX=${CXX:-/usr/bin/clang++-19}
INC=(-I "$D/ndkstub" -I "$D/nontype_functional/include" -I "$D/inc"
     -I "$D/sdk" -I "$D/sdk/Geode"
     -I "$D/sdk/Geode/cocos/include" -I "$D/sdk/Geode/cocos/extensions"
     -I "$PROJ/src")
# Fail loudly instead of "passing" when the toolchain or SDK is missing.
if [ ! -d "$D/sdk/Geode" ]; then
  echo "SDK headers missing at $D/sdk - run tests/setup-sdk.sh first." >&2
  exit 2
fi
if [ ! -x "$CXX" ]; then
  echo "Compiler $CXX not found - install clang-19 or set CXX." >&2
  exit 2
fi

FILES=("$@")
if [ ${#FILES[@]} -eq 0 ]; then
  FILES=("$PROJ"/src/*.cpp "$PROJ"/src/UI/*.cpp)
fi
fail=0
for f in "${FILES[@]}"; do
  out=$("$CXX" -std=c++2b -fsyntax-only -fdeclspec \
        -D__ANDROID__ -D__aarch64__ -DANDROID -DMAT_JSON_DYNAMIC=1 \
        "${INC[@]}" "$f" 2>&1)
  # Only real errors count; the vendored SDK headers emit their own warnings.
  errs=$(printf '%s\n' "$out" | grep -E "error:" || true)
  if [ -n "$errs" ]; then
    echo "== $(basename "$f")"
    printf '%s\n' "$errs" | head -25
    fail=1
  fi
done
[ $fail -eq 0 ] && echo "All sources syntax-check clean."
exit $fail
