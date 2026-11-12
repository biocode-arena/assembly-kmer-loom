#!/bin/sh
set -eu
cd "$(dirname "$0")"
g++ -O3 -march=native -std=c++17 -pthread -static-libstdc++ -static-libgcc graph.cpp -o assembler
