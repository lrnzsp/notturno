#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# L'app contro il firmware sul computer: il cuore (Core/), poi il modello dal vivo. Serve swiftc (Linux o Mac).
set -e
cd "$(dirname "$0")/.."
mkdir -p build/host
S="${SWIFTC:-swiftc}"
cc -O2 -w -DOBV_HOST -DAPP_VER='"1.0"' -Ifirmware/src -Ifirmware/gen -o build/host/remote firmware/src/obervave.c
"$S" -O -o build/host/prove_app ios/Notturno/Core/*.swift ios/Prove/Cuore/main.swift
build/host/prove_app
"$S" -O -o build/host/prove_modello ios/Notturno/Core/*.swift ios/Notturno/App/Modello.swift ios/Prove/Modello/main.swift
build/host/prove_modello
