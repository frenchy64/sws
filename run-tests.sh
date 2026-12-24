#!/usr/bin/env bash
#
# Builds and runs all unit tests in a single process (sws_unit_tests). REAPER does
# not need to be installed.
#
#   ./run-tests.sh                                 build and run all tests
#   ./run-tests.sh --gtest_filter='PersistColorsTest.*'
#
# Arguments are GoogleTest flags, e.g. --gtest_filter or --gtest_list_tests.
# Set SWS_TEST_BUILD_DIR to change the build directory (default: build-tests).

set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
build_dir="${SWS_TEST_BUILD_DIR:-$root/build-tests}"

cmake -S "$root" -B "$build_dir" \
  -DSWS_BUILD_TESTS=ON \
  -DBUILD_SWS_PYTHON=OFF \
  -DCMAKE_BUILD_TYPE=Debug

cmake --build "$build_dir" --target sws_unit_tests -j2 # --parallel

# Run from the build's tests directory, as ctest does
build_dir="$(cd "$build_dir" && pwd)"
cd "$build_dir/tests"
exec ./sws_unit_tests "$@"
