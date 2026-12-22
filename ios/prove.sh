#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Il cuore dell'app (Core/, solo Foundation) contro il firmware sul computer. Serve swiftc (Linux o Mac).
set -e
cd "$(dirname "$0")/.."
mkdir -p build/host
cc -O2 -w -DOBV_HOST -DAPP_VER='"1.0"' -Ifirmware/src -Ifirmware/gen -o build/host/remote firmware/src/obervave.c
"${SWIFTC:-swiftc}" -O -o build/host/prove_app ios/Notturno/Core/*.swift ios/Prove/main.swift
build/host/prove_app
