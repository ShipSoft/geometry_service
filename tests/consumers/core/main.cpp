// SPDX-FileCopyrightText: 2026 CERN for the benefit of the SHiP Collaboration
//
// SPDX-License-Identifier: LGPL-3.0-or-later

#include <SHiP/GeometryService/GeometryService.h>

// Only linked, never run: argc keeps the call from being optimised away.
int main(int argc, char** argv) {
    if (argc > 1) {
        return SHiP::GeometryService::fromFile(argv[1]) ? 0 : 1;
    }
    return 0;
}
