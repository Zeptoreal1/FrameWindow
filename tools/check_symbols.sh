#!/bin/sh
# usage: check_symbols.sh <llvm-nm> <mod.so> <lib.so>...   Every import must be exported by one of the libs.
nm=$1; mod=$2; shift 2; t=$(mktemp -d)
$nm -D --undefined-only "$mod" | awk '$1=="U"{print $2}' | sed 's/@.*//' | sort -u > $t/need
for l in "$@"; do $nm -D --defined-only "$l" | awk '{print $3}' | sed 's/@.*//'; done | sort -u > $t/have
echo "$(wc -l < $t/need) imports, missing: $(comm -23 $t/need $t/have | wc -l)"; comm -23 $t/need $t/have
