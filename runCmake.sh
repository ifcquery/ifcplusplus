#!/bin/sh
# Configure
cmake -S . -B build || exit 1

# Build the binaries
cmake --build build --config Release --parallel 8
