// SPDX-FileCopyrightText: 2025 CERN for the benefit of the SHiP Collaboration
//
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "SHiP/GeometryService/GeometryService.h"

#include "SHiP/GeometryService/GeoModel.h"

#include <GeoModelDBManager/GMDBManager.h>
#include <GeoModelRead/ReadGeoModel.h>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <system_error>
#include <utility>

namespace SHiP {

struct GeometryService::Impl {
    PVConstLink world;  ///< intrusive ref-counted GeoModel tree
};

/// Grants this file's free functions access to GeometryService internals.
struct GeometryServiceAccess {
    static std::unique_ptr<GeometryService> make(PVConstLink world) {
        auto impl =
            std::make_unique<GeometryService::Impl>(GeometryService::Impl{std::move(world)});
        return std::unique_ptr<GeometryService>(new GeometryService(std::move(impl)));
    }
    static const PVConstLink& world(const GeometryService& service) noexcept {
        return service.m_impl->world;
    }
};

GeometryService::GeometryService(std::unique_ptr<Impl> impl) : m_impl{std::move(impl)} {}

GeometryService::~GeometryService() = default;

// ----------------------------------------------------------------------------
// Factory: load from GeoModel .db file
// ----------------------------------------------------------------------------

std::unique_ptr<GeometryService> GeometryService::fromFile(const std::filesystem::path& dbPath) {
    // GMDBManager opens via sqlite3_open, which silently creates a missing
    // file; validate up front to fail with a clear message instead.
    if (!std::filesystem::is_regular_file(dbPath)) {
        throw std::runtime_error("GeometryService::fromFile: no such file: " + dbPath.string());
    }
    const auto db = std::make_shared<GMDBManager>(dbPath.string());
    // An existing but corrupt or non-GeoModel file leaves the manager
    // unopened; ReadGeoModel would fail deep inside library code otherwise.
    if (!db->checkIsDBOpen()) {
        throw std::runtime_error("GeometryService::fromFile: not a GeoModel database: " +
                                 dbPath.string());
    }
    GeoModelIO::ReadGeoModel reader(db);
    PVConstLink world = reader.buildGeoModel();
    if (!world) {
        throw std::runtime_error("GeometryService::fromFile: buildGeoModel returned null");
    }
    return GeometryServiceAccess::make(std::move(world));
}

// ----------------------------------------------------------------------------
// Factory: process-wide shared instance per geometry file
// ----------------------------------------------------------------------------

std::shared_ptr<GeometryService> GeometryService::sharedFromFile(
    const std::filesystem::path& dbPath) {
    static std::mutex registryMutex;
    static std::map<std::string, std::weak_ptr<GeometryService>> registry;

    // Canonicalisation needs an existing file; fromFile would also reject a
    // missing one, but only after the registry lookup keyed a bogus path.
    if (!std::filesystem::is_regular_file(dbPath)) {
        throw std::runtime_error("GeometryService::sharedFromFile: no such file: " +
                                 dbPath.string());
    }
    const auto key = std::filesystem::canonical(dbPath).string();

    // The lock is held across the load so concurrent first callers cannot
    // both read the file; contention is limited to job initialisation.
    const std::scoped_lock lk{registryMutex};
    std::erase_if(registry, [](const auto& entry) { return entry.second.expired(); });
    auto& slot = registry[key];
    if (auto existing = slot.lock()) {
        return existing;
    }
    std::shared_ptr<GeometryService> svc = fromFile(key);
    slot = svc;
    return svc;
}

// ----------------------------------------------------------------------------
// GeoModel interop (SHiP/GeometryService/GeoModel.h)
// ----------------------------------------------------------------------------

std::unique_ptr<GeometryService> geometryServiceFromWorld(PVConstLink world) {
    if (!world) {
        throw std::runtime_error("geometryServiceFromWorld: world is null");
    }
    return GeometryServiceAccess::make(std::move(world));
}

PVConstLink geoModelWorld(const GeometryService& service) {
    return GeometryServiceAccess::world(service);
}

// ----------------------------------------------------------------------------
// Geometry database lookup
// ----------------------------------------------------------------------------

namespace {

// Why `path` does not name a regular file (following symlinks): `why` is
// empty if it does. `system_error` marks a failure to check, such as a
// permission error or a symlink loop, rather than a missing or non-regular
// file.
struct FileCheck {
    std::string why;
    bool system_error = false;
};

FileCheck whyNotARegularFile(const std::filesystem::path& path) {
    std::error_code error;
    const auto status = std::filesystem::status(path, error);
    // Only ENOENT means missing. The standard library also reports ENOTDIR
    // (a symlink through a regular file) as not found, but that name could
    // not be checked.
    if (error) {
        if (error == std::errc::no_such_file_or_directory) {
            return {.why = "no such file"};
        }
        return {.why = error.message(), .system_error = true};
    }
    if (status.type() == std::filesystem::file_type::not_found) {
        return {.why = "no such file"};
    }
    if (!std::filesystem::is_regular_file(status)) {
        return {.why = "not a regular file"};
    }
    return {};
}

}  // namespace

std::filesystem::path resolveGeometryDbPath(const std::filesystem::path& path) {
    if (path.empty()) {
        throw std::runtime_error("Cannot locate geometry database: the path is empty");
    }
    const auto check = whyNotARegularFile(path);
    if (check.why.empty()) {
        return path;
    }
    std::string message =
        "Cannot locate geometry database '" + path.string() + "' (" + check.why + ").";
    if (path != path.filename()) {
        message +=
            " A path with directories is not looked up in SHIPGEOMETRY_ROOT; give a path that"
            " exists or a bare file name.";
        throw std::runtime_error(message);
    }
    // A file that could not be checked may be the database meant, so do not
    // silently use the installed one instead.
    if (check.system_error) {
        message +=
            " The installed geometry was not searched, since this may be the file meant; fix the"
            " error or give the full path.";
        throw std::runtime_error(message);
    }
    // An empty value counts as unset: it would make the lookup relative to
    // the working directory.
    // NOLINTNEXTLINE(concurrency-mt-unsafe): read-only, at configuration time
    const auto* root = std::getenv("SHIPGEOMETRY_ROOT");
    if (root == nullptr || *root == '\0') {
        message += std::string{" SHIPGEOMETRY_ROOT is "} + (root == nullptr ? "not set" : "empty") +
                   ", so the installed geometry was not searched; set it or give the full path.";
        throw std::runtime_error(message);
    }
    const auto resolved = std::filesystem::path{root} / "share" / "geometry" / path;
    const auto resolved_check = whyNotARegularFile(resolved);
    if (resolved_check.why.empty()) {
        return resolved;
    }
    message += " Also tried '" + resolved.string() + "' from SHIPGEOMETRY_ROOT (" +
               resolved_check.why + ").";
    throw std::runtime_error(message);
}

}  // namespace SHiP
