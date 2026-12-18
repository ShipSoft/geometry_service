# SPDX-FileCopyrightText: 2026 CERN for the benefit of the SHiP Collaboration
#
# SPDX-License-Identifier: LGPL-3.0-or-later

# Downstream project that asks for no components: it must configure and link
# without GeoModel or Geant4 in its own find_package calls.
cmake_minimum_required(VERSION 3.24)
project(core_consumer LANGUAGES CXX)

find_package(SHiPGeometryService 0.7 REQUIRED)

add_executable(core_consumer main.cpp)
target_link_libraries(core_consumer PRIVATE SHiP::GeometryService)
