#!/usr/bin/env bash
# mayhem/build.sh — build the doriax engine (static libdoriax.a, headless Linux server build:
# dummy graphics backend, no window/GL/audio deps; every library is vendored in engine/libs) and
# link the fuzz harnesses in mayhem/harnesses against it.
#   1) engine with $SANITIZER_FLAGS $DEBUG_FLAGS  -> mayhem/build/fuzz
#   2) each harness twice: libFuzzer binary /mayhem/<name> and /mayhem/<name>-standalone
#   3) engine with normal flags + mayhem/harnesses/selftest.cpp -> mayhem/build/test (run by test.sh)
# Build dirs live under mayhem/build/, which upstream's .gitignore ("build") already ignores.
set -euo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH

: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${STANDALONE_FUZZ_MAIN:=/opt/mayhem/StandaloneFuzzTargetMain.c}"
: "${MAYHEM_JOBS:=$(nproc)}"
: "${COVERAGE_FLAGS=}"
export SANITIZER_FLAGS DEBUG_FLAGS CC CXX LIB_FUZZING_ENGINE MAYHEM_JOBS COVERAGE_FLAGS

cd "$SRC"
H="$SRC/mayhem/harnesses"

# configure_engine <builddir> <c/cxx flags> <build type>
configure_engine() {
    cmake -S engine -B "$1" -G Ninja \
        -DDORIAX_HEADLESS=ON \
        -DCMAKE_BUILD_TYPE="$3" \
        -DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
        -DCMAKE_C_FLAGS="$2" -DCMAKE_CXX_FLAGS="$2"
    cmake --build "$1" -j"$MAYHEM_JOBS" --target doriax
}

# engine_cflags <builddir>: the -D/-I flags the engine compiles Model.cpp with, so the harnesses
# see the same headers and configuration (class layouts depend on the defines).
engine_cflags() {
    python3 - "$1/compile_commands.json" <<'PY'
import json, shlex, sys
for e in json.load(open(sys.argv[1])):
    if e["file"].endswith("core/object/Model.cpp"):
        args = shlex.split(e["command"]) if "command" in e else e["arguments"]
        out, i = [], 0
        while i < len(args):
            a = args[i]
            if a in ("-I", "-isystem", "-D"):
                out += [a, args[i + 1]]; i += 2; continue
            if a.startswith(("-I", "-D", "-isystem", "-std=")):
                out.append(a)
            i += 1
        print(" ".join(shlex.quote(x) for x in out))
        break
PY
}

engine_libs() {
    # libdoriax.a plus every vendored static lib the engine build produced
    echo "$1/libdoriax.a"
    find "$1" -name '*.a' ! -name libdoriax.a | sort
}

# 1) sanitized engine, with libFuzzer's coverage instrumentation (-fsanitize=fuzzer-no-link) on the
#    engine and the harness objects so the fuzzer sees edges in the code it explores.
FB="$SRC/mayhem/build/fuzz"
COV_FLAGS=""
[ -n "$LIB_FUZZING_ENGINE" ] && COV_FLAGS="-fsanitize=fuzzer-no-link"
# stb_image takes any width/height up to 2^24 a header claims and allocates w*h*comp before reading
# a pixel, so a 20-byte header is a multi-GB allocation (libFuzzer/Mayhem report it as an OOM, not a
# memory-safety bug). The engine sets no cap; cap the fuzz build with stb's own STBI_MAX_DIMENSIONS
# (over the cap stbi_load fails with "too large", like any other bad image). 4096 keeps the largest
# decode buffer (4096^2 x 4 channels x 4-byte HDR floats) at 256 MB, under the 2 GB malloc limit,
# and reaches every decoder path a larger image would.
STB_CAP="-DSTBI_MAX_DIMENSIONS=4096"
# No CMAKE_BUILD_TYPE: RelWithDebInfo/Release add -DNDEBUG, which compiles out every assert in the
# engine and the vendored libs (stb_image/stb_truetype STBI_ASSERT/STBTT_assert map to assert). An
# empty build type adds no flags, so the optimisation level is set here and asserts stay live.
configure_engine "$FB" "$SANITIZER_FLAGS $COV_FLAGS $DEBUG_FLAGS -O1 $STB_CAP" ""
FUZZ_CFLAGS="$(engine_cflags "$FB")"
mapfile -t FUZZ_LIBS < <(engine_libs "$FB")

# 2) harnesses
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c "$STANDALONE_FUZZ_MAIN" -o "$FB/standalone_main.o"
$CXX $SANITIZER_FLAGS $DEBUG_FLAGS -c "$SRC/mayhem/lsan_off.cc" -o "$FB/lsan_off.o"
for t in fuzz_model_obj fuzz_model_gltf fuzz_texture_image fuzz_texture_svg fuzz_shader_sdat \
         fuzz_network_session fuzz_font_text fuzz_sound_wav; do
    eval "$CXX -std=c++17 $SANITIZER_FLAGS $COV_FLAGS $DEBUG_FLAGS -O1 $FUZZ_CFLAGS -I\"$H\" -c \"$H/$t.cpp\" -o \"$FB/$t.o\""
    $CXX $SANITIZER_FLAGS $DEBUG_FLAGS $LIB_FUZZING_ENGINE "$FB/$t.o" "$FB/lsan_off.o" \
        -Wl,--start-group "${FUZZ_LIBS[@]}" -Wl,--end-group -ldl -lm -lpthread -o "/mayhem/$t"
    $CXX $SANITIZER_FLAGS $DEBUG_FLAGS "$FB/$t.o" "$FB/standalone_main.o" "$FB/lsan_off.o" \
        -Wl,--start-group "${FUZZ_LIBS[@]}" -Wl,--end-group -ldl -lm -lpthread -o "/mayhem/$t-standalone"
done

# 3) functional self-test, normal flags
TB="$SRC/mayhem/build/test"
configure_engine "$TB" "$COVERAGE_FLAGS" Release
TEST_CFLAGS="$(engine_cflags "$TB")"
mapfile -t TEST_LIBS < <(engine_libs "$TB")
eval "$CXX -std=c++17 -O1 $COVERAGE_FLAGS $TEST_CFLAGS -I\"$H\" -c \"$H/selftest.cpp\" -o \"$TB/selftest.o\""
$CXX $COVERAGE_FLAGS "$TB/selftest.o" -Wl,--start-group "${TEST_LIBS[@]}" -Wl,--end-group \
    -ldl -lm -lpthread -o "$TB/doriax_selftest"
