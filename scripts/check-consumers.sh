#!/usr/bin/env bash
# SPDX-License-Identifier: LGPL-3.0-or-later
# Copyright (C) CERN for the benefit of the SHiP Collaboration
#
# Install the library as shared and as static libraries, then configure and
# build the projects in tests/consumers against each installation. This
# checks the installed package config, which the in-tree tests never load.

set -euo pipefail

src=$(cd "$(dirname "$0")/.." && pwd)
work=${1:-$src/build-consumers}
prefix_path=${CONDA_PREFIX:-}

for kind in shared static; do
    if [[ $kind == shared ]]; then shared=ON; else shared=OFF; fi
    build=$work/$kind/build
    install=$work/$kind/install

    echo "::group::install ($kind)"
    cmake -S "$src" -B "$build" -G Ninja \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_PREFIX_PATH="$prefix_path" \
        -DCMAKE_INSTALL_PREFIX="$install" \
        -DBUILD_SHARED_LIBS=$shared \
        -DBUILD_TESTING=OFF
    cmake --build "$build" -j
    cmake --install "$build"
    echo "::endgroup::"

    for consumer in core g4; do
        echo "::group::$consumer consumer ($kind)"
        # Only the installation is on the prefix path: the package config
        # has to find GeoModel and Geant4 on its own.
        cmake -S "$src/tests/consumers/$consumer" \
            -B "$work/$kind/$consumer" -G Ninja \
            -DCMAKE_BUILD_TYPE=Release \
            -DCMAKE_PREFIX_PATH="$install"
        cmake --build "$work/$kind/$consumer" -j
        echo "::endgroup::"
    done
done

echo "All consumers configured and built."
