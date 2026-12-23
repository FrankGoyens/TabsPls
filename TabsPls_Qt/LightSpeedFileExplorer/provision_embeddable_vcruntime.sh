#!/bin/bash

set -e

if [ "$#" -ne 1 ]; then
    echo "Usage: $0 OUTPUT_DIR"
    exit 1
fi

mkdir -p "$1"

runtime_dir=$(find "$VCINSTALLDIR/Redist/MSVC" -type d -path '*/x64/Microsoft.VC*.CRT' | sort -V | tail -n 1)
if [ -z "$runtime_dir" ]; then
    echo "No x64 Visual C++ runtime directory was found."
    exit 1
fi

for runtime_file in vcruntime140.dll vcruntime140_1.dll msvcp140.dll; do
    if [ ! -f "$runtime_dir/$runtime_file" ]; then
        echo "Missing runtime file: $runtime_dir/$runtime_file"
        exit 1
    fi
    cp "$runtime_dir/$runtime_file" "$1/"
done
