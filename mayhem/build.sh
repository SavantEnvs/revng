#!/usr/bin/env bash
#
# mayhem/build.sh — build revng's model libraries, the fuzz harness(es) and the upstream unit
# tests used by mayhem/test.sh. Runs in /mayhem as `mayhem`; re-runnable and offline.
#
# revng needs rev.ng's LLVM 16 fork and libc++ 16; the Dockerfile unpacks rev.ng's prebuilt
# orchestra archives into $ORC. Everything here compiles with the base image's clang (by name),
# using libc++ 16's headers from $ORC instead of the system C++ library.
#
#   mayhem/build-fuzz  revng libs with $SANITIZER_FLAGS + SanCov, plus the libFuzzer harnesses
#   mayhem/build-test  revng libs + upstream Boost.Test unit tests with normal flags (test.sh)
set -euo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH

: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${MAYHEM_JOBS:=$(nproc)}"
: "${COVERAGE_FLAGS=}"
: "${SRC:=/mayhem}"
: "${ORC:=/opt/toolchains/deps/revng-orchestra-llvm16}"
export CC CXX

cd "$SRC"

LLVM_PREFIX="$ORC/lib64/llvm/llvm"
LLVM_LIB="$LLVM_PREFIX/lib"
CXXRT="$ORC/lib64/llvm/clang-release"
CXXRT_LIB="$CXXRT/lib/x86_64-unknown-linux-gnu"
# libc++ 16 headers (revng instantiates libc++-16 internals, see include/revng/Support/ExplicitSpecializations.h)
LIBCXX_INC="-nostdinc++ -isystem $CXXRT/include/x86_64-unknown-linux-gnu/c++/v1 -isystem $CXXRT/include/c++/v1"
# Boost 1.81 headers (header-only users such as revngABI's SmallMap include boost/variant.hpp directly)
LIBCXX_INC="$LIBCXX_INC -isystem $ORC/include"
[ -f "$ORC/include/boost/variant.hpp" ] || { echo "Boost headers missing under $ORC/include" >&2; exit 1; }
LIBCXX_LINK="-stdlib=libc++ -L$CXXRT_LIB -Wl,-rpath,$CXXRT_LIB -Wl,-rpath,$LLVM_LIB -Wl,-rpath,$ORC/lib64"

# LLVM's cl::opt<enum> idiom stores out-of-range placeholder values (llvm/Support/CommandLine.h:587),
# which UBSan's `enum` check reports at load time in every revng library; only that check is relaxed.
UBSAN_RELAX="-fno-sanitize=enum"

# `npm install` is only needed for revng's TypeScript bindings, which the generated-model custom
# commands drag in; we build no TypeScript, so an offline no-op stands in for npm.
make_npm_shim() {
  mkdir -p "$1/.npm-shim"
  printf '#!/bin/sh\nmkdir -p node_modules && touch node_modules/.package-lock.json\n' > "$1/.npm-shim/npm"
  chmod +x "$1/.npm-shim/npm"
}

configure_revng() { # <build dir> <cxx flags> <c flags> <link flags>
  cmake -S "$SRC" -B "$1" -G Ninja \
    -DCMAKE_BUILD_TYPE=Debug \
    -DCMAKE_CXX_FLAGS="$LIBCXX_INC $2" \
    -DCMAKE_C_FLAGS="$3" \
    -DCMAKE_CXX_FLAGS_DEBUG="$DEBUG_FLAGS -Wno-error" \
    -DCMAKE_C_FLAGS_DEBUG="$DEBUG_FLAGS -Wno-error" \
    -DCMAKE_EXE_LINKER_FLAGS="$4 $LIBCXX_LINK" \
    -DCMAKE_SHARED_LINKER_FLAGS="$4 $LIBCXX_LINK" \
    -DLLVM_DIR="$LLVM_LIB/cmake/llvm" \
    -DMLIR_DIR="$LLVM_LIB/cmake/mlir" \
    -DClang_DIR="$LLVM_LIB/cmake/clang" \
    -DBoost_DIR="$ORC/lib64/cmake/Boost-1.81.0" \
    -DTARGET_CLANG=clang
}

# 1) Fuzz build: the revng model libraries, sanitized and with SanCov so the fuzzed code is covered.
FUZZ_DIR="$SRC/mayhem/build-fuzz"
PROJ_FLAGS="$SANITIZER_FLAGS -fsanitize=fuzzer-no-link $UBSAN_RELAX $DEBUG_FLAGS"
configure_revng "$FUZZ_DIR" "$PROJ_FLAGS" "$PROJ_FLAGS" "$SANITIZER_FLAGS"
make_npm_shim "$FUZZ_DIR"
# copy_share installs share/revng (ABI definitions, which the binary importer loads at run time)
# under the build root, where revng::ResourceFinder looks for it (lib/Support/ResourceFinder.cpp).
PATH="$FUZZ_DIR/.npm-shim:$PATH" ninja -C "$FUZZ_DIR" -j"$MAYHEM_JOBS" \
  revngModel revngModelPasses revngSupport revngModelImporterBinary copy_share

# 2) Harnesses: libFuzzer binary + standalone reproducer each.
HARNESS_CXXFLAGS="$LIBCXX_INC -std=c++20 -fno-rtti -fno-exceptions $SANITIZER_FLAGS $UBSAN_RELAX $DEBUG_FLAGS \
  -D_GNU_SOURCE -D__STDC_CONSTANT_MACROS -D__STDC_FORMAT_MACROS -D__STDC_LIMIT_MACROS \
  -I$SRC/include -I$FUZZ_DIR/include -I$LLVM_PREFIX/include"
REVNG_LIBS="$FUZZ_DIR/lib/revng/analyses/librevngModel.so $FUZZ_DIR/lib/librevngModelPasses.so $FUZZ_DIR/lib/librevngSupport.so"
IMPORTER_LIB="$(find "$FUZZ_DIR/lib" -name librevngModelImporterBinary.so | head -n1)"
[ -n "$IMPORTER_LIB" ] || { echo "librevngModelImporterBinary.so not built" >&2; exit 1; }
# fuzz_debug_info_import calls the DWARF/PDB importers, abi::registerDefaultFunctionPrototype and
# importerOptions() (the importer cl::opt defaults, in revngModelImporterBinary) directly.
DEBUGINFO_LIBS=""
for l in revngModelImporterDebugInfo revngABI; do
  f="$(find "$FUZZ_DIR/lib" -name "lib$l.so" | head -n1)"
  [ -n "$f" ] || { echo "lib$l.so not built" >&2; exit 1; }
  DEBUGINFO_LIBS="$DEBUGINFO_LIBS $f -Wl,-rpath,$(dirname "$f")"
done
DEBUGINFO_LIBS="$IMPORTER_LIB $DEBUGINFO_LIBS $LLVM_LIB/libLLVMBinaryFormat.so.16"
LLVM_LIBS="$LLVM_LIB/libLLVMSupport.so.16 $LLVM_LIB/libLLVMCore.so.16 $LLVM_LIB/libLLVMObject.so.16"
# Debian's libFuzzer runtime is built against libstdc++; revng and LLVM use libc++ (std::__1), so both
# C++ libraries are linked and never share types.
# --no-as-needed keeps librevngModelPasses.so, whose passes register themselves from static constructors.
HARNESS_LINK="$LIBCXX_LINK -Wl,-rpath,$FUZZ_DIR/lib:$FUZZ_DIR/lib/revng/analyses -Wl,--no-as-needed $REVNG_LIBS $LLVM_LIBS"
STDCXX_FOR_LIBFUZZER="$(${CXX} -print-file-name=libstdc++.so)"

$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c "$SRC/mayhem/lsan_off.cc" -o "$FUZZ_DIR/lsan_off.o"
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c "$STANDALONE_FUZZ_MAIN" -o "$FUZZ_DIR/standalone_main.o"

for h in fuzz_model_yaml fuzz_model_diff fuzz_model_passes fuzz_apiset_schema fuzz_binary_import fuzz_debug_info_import; do
  EXTRA=""
  [ "$h" = fuzz_binary_import ] && EXTRA="$IMPORTER_LIB"
  [ "$h" = fuzz_debug_info_import ] && EXTRA="$DEBUGINFO_LIBS"
  $CXX $HARNESS_CXXFLAGS $LIB_FUZZING_ENGINE "$SRC/mayhem/$h.cpp" "$FUZZ_DIR/lsan_off.o" \
    -o "$FUZZ_DIR/$h" $HARNESS_LINK $EXTRA "$STDCXX_FOR_LIBFUZZER"
  $CXX $HARNESS_CXXFLAGS "$SRC/mayhem/$h.cpp" "$FUZZ_DIR/lsan_off.o" "$FUZZ_DIR/standalone_main.o" \
    -o "$FUZZ_DIR/$h-standalone" $HARNESS_LINK $EXTRA
done

# 3) Test build: upstream's model unit tests (Boost.Test) with the project's normal flags.
TEST_DIR="$SRC/mayhem/build-test"
configure_revng "$TEST_DIR" "$COVERAGE_FLAGS" "$COVERAGE_FLAGS" "$COVERAGE_FLAGS"
make_npm_shim "$TEST_DIR"
PATH="$TEST_DIR/.npm-shim:$PATH" ninja -C "$TEST_DIR" -j"$MAYHEM_JOBS" \
  test_model test_model_type test_keyedobjectscontainers
