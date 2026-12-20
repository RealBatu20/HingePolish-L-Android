#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build
c++ -std=c++20 -Wall -Wextra -Werror -fsanitize=address,undefined -g -Iinclude tests/hinge.cpp -o build/hinge-test
build/hinge-test
