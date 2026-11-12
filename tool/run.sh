#!/bin/sh
set -eu
if [ "$#" -ne 3 ]; then
  echo "usage: assemble/run.sh <manifest.tsv> <out.fa> <threads>" >&2
  exit 2
fi
exec "$(dirname "$0")/assembler" "$1" "$2" "$3"
