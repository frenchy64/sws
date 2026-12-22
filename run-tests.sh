#!/usr/bin/env bash
#
# Builds and runs the unit tests. REAPER does not need to be installed.
#
#   ./run-tests.sh              build and run all tests
#   ./run-tests.sh -R Commit    extra arguments are passed to ctest
#
# Set SWS_TEST_BUILD_DIR to change the build directory (default: build-tests).

set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
build_dir="${SWS_TEST_BUILD_DIR:-$root/build-tests}"

cmake -S "$root" -B "$build_dir" \
  -DSWS_BUILD_TESTS=ON \
  -DBUILD_SWS_PYTHON=OFF \
  -DCMAKE_BUILD_TYPE=Debug

cmake --build "$build_dir" --target br_envelope_tests --parallel

ctest --test-dir "$build_dir" --output-on-failure "$@"
