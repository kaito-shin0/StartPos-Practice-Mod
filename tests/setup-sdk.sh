#!/bin/bash
# Rebuilds the SDK used to syntax-check this mod against the real
# Geode 6.1.0 / GD 2.2091 Android64 headers. Downloads into ~/.cache only;
# nothing here is part of the mod or its build.
set -e
D=~/.cache/freecode-deps
mkdir -p "$D"
cd "$D"

fetch() { # url outfile
  [ -s "$2" ] || curl -sL --max-time 180 "$1" -o "$2"
}

# 1. Geode 6.1.0 source (loader headers + cocos2d headers)
fetch https://github.com/geode-sdk/geode/archive/refs/tags/v6.1.0.tar.gz geode-src.tgz
[ -d geode-6.1.0 ] || tar xzf geode-src.tgz

# 2. Bindings repo (Enums.hpp/ObjectIDs.hpp + the codegen source)
[ -d bindings ] || git clone --depth 1 -q https://github.com/geode-sdk/bindings.git bindings

# 3. Codegen binary: generates the 2.2091 binding headers for Android64
fetch https://github.com/geode-sdk/bindings/releases/download/codegen/geode-codegen-linux codegen
chmod +x codegen
rm -rf codegen-out && mkdir -p codegen-out
./codegen Android64 bindings/bindings/2.2091 codegen-out

# 4. Third-party headers the SDK includes
fetch https://github.com/geode-sdk/nontype_functional/archive/refs/heads/main.tar.gz nt.tgz
[ -d nontype_functional ] || { tar xzf nt.tgz; mv nontype_functional-main nontype_functional; }

for spec in \
  "dankmeme01/asp2 v1.6.4 asp" \
  "dankmeme01/arc v1.6.6 arc" \
  "geode-sdk/json v4.1.0 json" \
  "geode-sdk/TulipHook v3.1.16 tulip" \
  "fmtlib/fmt 12.2.0 fmt"; do
  set -- $spec
  name=${1##*/}; ver=$2; tag=$3
  fetch "https://github.com/$1/archive/refs/tags/$ver.tar.gz" "$tag.tgz"
  [ -d "$name-$ver" ] || tar xzf "$tag.tgz"
done
curl -sL --max-time 90 "https://github.com/geode-sdk/result/archive/1668d22.tar.gz" -o result.tgz
[ -d result-1668d22ec3385453a9dd3cb029dee6ce5ed83747 ] || tar xzf result.tgz

# 5. Assemble the include tree
rm -rf sdk inc ndkstub
mkdir -p inc sdk ndkstub/android ndkstub/GLES2 ndkstub/KHR
cp -r geode-6.1.0/loader/include/Geode sdk/
cp -r codegen-out/Geode/binding sdk/Geode/
cp -r codegen-out/Geode/modify sdk/Geode/
cp -n codegen-out/Geode/*.hpp sdk/Geode/
cp -rn bindings/bindings/include/Geode/* sdk/Geode/
cp -rn sdk/Geode/fmod/* sdk/Geode/
for d in asp2-1.6.4/include arc-1.6.6/include json-4.1.0/include \
         fmt-12.2.0/include TulipHook-3.1.16/include result-1668d22*/include; do
  cp -rn "$d"/* inc/ 2>/dev/null || true
done

# 6. Minimal NDK stubs: only the log and GL headers cocos2d includes
cat > ndkstub/android/log.h <<'EOF'
#pragma once
#include <cstdarg>
typedef enum android_LogPriority {
    ANDROID_LOG_UNKNOWN = 0, ANDROID_LOG_DEFAULT, ANDROID_LOG_VERBOSE,
    ANDROID_LOG_DEBUG, ANDROID_LOG_INFO, ANDROID_LOG_WARN, ANDROID_LOG_ERROR,
    ANDROID_LOG_FATAL, ANDROID_LOG_SILENT
} android_LogPriority;
extern "C" int __android_log_print(int prio, const char* tag, const char* fmt, ...);
extern "C" int __android_log_vprint(int prio, const char* tag, const char* fmt, va_list ap);
EOF
printf '#pragma once\nstruct AAssetManager;\nstruct AAsset;\n' > ndkstub/android/asset_manager.h
printf '#pragma once\n#include <KHR/khrplatform.h>\n' > ndkstub/GLES2/gl2platform.h
cat > ndkstub/KHR/khrplatform.h <<'EOF'
#pragma once
#include <cstdint>
typedef int8_t   khronos_int8_t;
typedef uint8_t  khronos_uint8_t;
typedef int16_t  khronos_int16_t;
typedef uint16_t khronos_uint16_t;
typedef int32_t  khronos_int32_t;
typedef uint32_t khronos_uint32_t;
typedef int64_t  khronos_int64_t;
typedef uint64_t khronos_uint64_t;
typedef float    khronos_float_t;
typedef long     khronos_intptr_t;
typedef long     khronos_ssize_t;
typedef unsigned long khronos_usize_t;
EOF
cat > ndkstub/GLES2/gl2.h <<'EOF'
#pragma once
#include <KHR/khrplatform.h>
typedef unsigned int GLenum;
typedef unsigned char GLboolean;
typedef unsigned int GLbitfield;
typedef void GLvoid;
typedef khronos_int8_t GLbyte;
typedef khronos_uint8_t GLubyte;
typedef khronos_int16_t GLshort;
typedef khronos_uint16_t GLushort;
typedef int GLint;
typedef unsigned int GLuint;
typedef int GLsizei;
typedef khronos_float_t GLfloat;
typedef khronos_float_t GLclampf;
typedef char GLchar;
typedef khronos_intptr_t GLintptr;
typedef khronos_ssize_t GLsizeiptr;
#define GL_DEPTH24_STENCIL8_OES 0x88F0
#define GL_WRITE_ONLY_OES 0x88B9
#define GL_BGRA_EXT 0x80E1
EOF
cat > ndkstub/GLES2/gl2ext.h <<'EOF'
#pragma once
#include <GLES2/gl2.h>
typedef void (*PFNGLGENVERTEXARRAYSOESPROC)(GLsizei, GLuint*);
typedef void (*PFNGLBINDVERTEXARRAYOESPROC)(GLuint);
typedef void (*PFNGLDELETEVERTEXARRAYSOESPROC)(GLsizei, const GLuint*);
typedef void* (*PFNGLMAPBUFFEROESPROC)(GLenum, GLenum);
typedef GLboolean (*PFNGLUNMAPBUFFEROESPROC)(GLenum);
#define GL_GLEXT_PROTOTYPES 1
EOF

# 7. Small local fix: this SDK header uses std::strcmp without including
# <cstring>, which GCC's libstdc++ pulls in transitively but clang's does not.
python3 - "$D/sdk/Geode/platform/ItaniumCast.hpp" <<'PY'
import sys
p = sys.argv[1]
s = open(p).read()
if '#include <cstring>' not in s:
    lines = s.split('\n')
    for i, line in enumerate(lines):
        if line.startswith('#include'):
            lines.insert(i, '#include <cstring>')
            break
    open(p, 'w').write('\n'.join(lines))
PY

echo "SDK ready: $(ls sdk/Geode/binding/*.hpp | wc -l) binding headers"
