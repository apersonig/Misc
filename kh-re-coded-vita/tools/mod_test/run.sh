#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
mkdir -p build/mod_test
cc -std=gnu11 -O2 -Wall -Wextra -I tools/mod_test/include -Iplatform -Iplatform/core \
    tools/mod_test/test.c platform/core/mod.c -o build/mod_test/test
build/mod_test/test
