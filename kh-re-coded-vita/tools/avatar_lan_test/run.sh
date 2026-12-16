#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
mkdir -p build/avatar_lan_test
cc -std=gnu11 -O2 -Wall -Wextra \
    -Itools/avatar_lan_test/fake -Iplatform -Iplatform/hw -Iplatform/core \
    tools/avatar_lan_test/test.c platform/hw/avatar_lan.c platform/hw/avatar_local.c \
    -o build/avatar_lan_test/test
build/avatar_lan_test/test
