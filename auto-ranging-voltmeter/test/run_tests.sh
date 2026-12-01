#!/usr/bin/env bash
# Compiles the voltmeter sketch on the PC against mocked Arduino/ADS1115 headers and runs the tests.
set -euo pipefail
cd "$(dirname "$0")"
g++ -std=c++17 -Wall -Wextra -Wno-unused-parameter -I stubs -x c++ host_test.cpp -o /tmp/voltmeter_host_test
/tmp/voltmeter_host_test
