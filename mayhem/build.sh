#!/usr/bin/env bash
#
# mayhem/build.sh — builds libtvm_ffi's sources (no CMake: the sources are compiled directly, which needs
# only the dlpack headers cached under /opt/toolchains/deps) twice: sanitized + SanCov for the three fuzz
# harnesses and their -standalone reproducers, and with normal flags for upstream's tests/cpp gtest suite plus mayhem/selftest (run by test.sh).
set -euo pipefail

[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${MAYHEM_JOBS:=$(nproc)}"
: "${COVERAGE_FLAGS=}"
export SANITIZER_FLAGS DEBUG_FLAGS CC CXX LIB_FUZZING_ENGINE MAYHEM_JOBS COVERAGE_FLAGS

SRC="${SRC:-/mayhem}"
cd "$SRC"

DLPACK=/opt/toolchains/deps/dlpack-6eca9e6/src/include
DEFS="-DTVM_FFI_USE_LIBBACKTRACE=0 -DTVM_FFI_BACKTRACE_ON_SEGFAULT=0"
INC="-I$SRC/include -I$DLPACK -I$SRC/src"
SOURCES=$(ls src/ffi/*.cc src/ffi/extra/*.cc | grep -v -E 'backtrace_win|/testing/')

# compile_all <objdir> <flags...>: one object per source, in parallel, skipping up-to-date ones
compile_all() {
  local objdir="$1"; shift
  mkdir -p "$objdir"
  printf '%s\n' $SOURCES | xargs -P "$MAYHEM_JOBS" -I{} bash -c '
    src="$1"; objdir="$2"; shift 2
    o="$objdir/$(echo "$src" | tr / _).o"
    [ "$o" -nt "$src" ] || '"$CXX"' -std=c++20 -fPIC "$@" -c "$src" -o "$o"
  ' _ {} "$objdir" "$@"
}

# 1) the sanitized, coverage-instrumented library objects (the fuzzed code)
# shellcheck disable=SC2086
compile_all build-mayhem/fuzz -O1 $SANITIZER_FLAGS -fsanitize=fuzzer-no-link $DEBUG_FLAGS $DEFS $INC
# shellcheck disable=SC2086
$CXX $SANITIZER_FLAGS $DEBUG_FLAGS -c mayhem/lsan_off.cc -o build-mayhem/lsan_off.o
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -x c -c "$STANDALONE_FUZZ_MAIN" -o build-mayhem/standalone_main.o

# 2) harnesses: libFuzzer binary + standalone reproducer
LIBS="-lpthread -ldl"
for h in json_parse json_graph dtype_parse; do
  # shellcheck disable=SC2086
  $CXX -std=c++20 -O1 $SANITIZER_FLAGS -fsanitize=fuzzer-no-link $DEBUG_FLAGS $DEFS $INC -c "mayhem/fuzz_$h.cc" -o "build-mayhem/fuzz_$h.o"
  # shellcheck disable=SC2086
  $CXX $SANITIZER_FLAGS $DEBUG_FLAGS $LIB_FUZZING_ENGINE "build-mayhem/fuzz_$h.o" build-mayhem/fuzz/*.o build-mayhem/lsan_off.o $LIBS -o "$SRC/fuzz_$h"
  # shellcheck disable=SC2086
  $CXX $SANITIZER_FLAGS $DEBUG_FLAGS "build-mayhem/fuzz_$h.o" build-mayhem/standalone_main.o build-mayhem/fuzz/*.o build-mayhem/lsan_off.o $LIBS -o "$SRC/fuzz_$h-standalone"
done

# 3) the known-answer suite, with the project's NORMAL flags (no sanitizer, no -gdwarf-3)
# shellcheck disable=SC2086
compile_all build-tests/obj -O1 $COVERAGE_FLAGS $DEFS $INC
# shellcheck disable=SC2086
$CXX -std=c++20 -O1 $COVERAGE_FLAGS $DEFS $INC mayhem/selftest.cc build-tests/obj/*.o $LIBS $COVERAGE_FLAGS -o build-tests/selftest

# 4) upstream's gtest suite (tests/cpp/test*.cc + extra/test*.cc), normal flags, googletest from the image cache
GTEST=/opt/toolchains/deps/googletest-1.14.0/src/googletest
GTINC="-I$GTEST/include -I$GTEST"
mkdir -p build-tests/gtest
# shellcheck disable=SC2086
for f in "$GTEST/src/gtest-all.cc" "$GTEST/src/gtest_main.cc"; do
  o="build-tests/gtest/$(basename "$f" .cc).o"
  [ "$o" -nt "$f" ] || $CXX -std=c++20 -O1 $GTINC -c "$f" -o "$o"
done
# like upstream: libtvm_ffi.so and libtvm_ffi_testing.so, with the test binary linked against both
$CXX -shared $COVERAGE_FLAGS build-tests/obj/*.o $LIBS -o build-tests/libtvm_ffi.so
[ build-tests/testing.o -nt src/ffi/testing/testing.cc ] || \
  $CXX -std=c++20 -fPIC -O1 $COVERAGE_FLAGS $DEFS -DTVM_FFI_DLL_EXPORT_INCLUDE_METADATA=1 $INC -c src/ffi/testing/testing.cc -o build-tests/testing.o
$CXX -shared $COVERAGE_FLAGS build-tests/testing.o -Lbuild-tests -ltvm_ffi -Wl,-rpath,'$ORIGIN' $LIBS -o build-tests/libtvm_ffi_testing.so
mkdir -p build-tests/tobj
printf '%s\n' tests/cpp/test*.cc tests/cpp/extra/test*.cc | xargs -P "$MAYHEM_JOBS" -I{} bash -c '
  src="$1"; shift
  o="build-tests/tobj/$(echo "$src" | tr / _).o"
  [ "$o" -nt "$src" ] || '"$CXX"' -std=c++20 -O1 "$@" -c "$src" -o "$o"
' _ {} $COVERAGE_FLAGS $DEFS $INC $GTINC
# shellcheck disable=SC2086
$CXX -std=c++20 $COVERAGE_FLAGS build-tests/tobj/*.o build-tests/gtest/*.o -Lbuild-tests -ltvm_ffi -ltvm_ffi_testing -Wl,-rpath,'$ORIGIN' $LIBS -o build-tests/tvm_ffi_tests
