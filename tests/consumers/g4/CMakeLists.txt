# SPDX-FileCopyrightText: 2026 CERN for the benefit of the SHiP Collaboration
#
# SPDX-License-Identifier: LGPL-3.0-or-later

# Downstream project that asks for the G4 component only.
cmake_minimum_required(VERSION 3.24)
project(g4_consumer LANGUAGES CXX)

find_package(SHiPGeometryService 0.7 REQUIRED COMPONENTS G4)

add_executable(g4_consumer main.cpp)
target_link_libraries(g4_consumer PRIVATE SHiP::GeometryServiceG4)
