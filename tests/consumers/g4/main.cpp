// SPDX-FileCopyrightText: 2026 CERN for the benefit of the SHiP Collaboration
//
// SPDX-License-Identifier: LGPL-3.0-or-later

#include <SHiP/GeometryService/Geant4Geometry.h>
#include <SHiP/GeometryService/GeometryService.h>

// Only linked, never run: argc keeps the calls from being optimised away.
int main(int argc, char** argv) {
    if (argc > 1) {
        auto service = SHiP::GeometryService::sharedFromFile(argv[1]);
        return SHiP::Geant4Geometry::of(service) ? 0 : 1;
    }
    return 0;
}
