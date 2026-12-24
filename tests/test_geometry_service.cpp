// SPDX-FileCopyrightText: 2025 CERN for the benefit of the SHiP Collaboration
//
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "SHiP/GeometryService/GeometryService.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <memory>
#include <stdexcept>
#include <string>
#include <system_error>
#include <unistd.h>

using Catch::Matchers::ContainsSubstring;
using SHiP::GeometryService;

TEST_CASE("GeometryServiceTest.FromFileMissingFileThrows", "[geometry_service]") {
    CHECK_THROWS_AS(GeometryService::fromFile("/nonexistent/path.db"), std::runtime_error);
}

TEST_CASE("GeometryServiceTest.FromFileCorruptFileThrows", "[geometry_service]") {
    const auto path = std::filesystem::temp_directory_path() /
                      ("shipgeomsvc_corrupt_" + std::to_string(getpid()) + ".db");
    {
        std::ofstream out{path};
        out << "not a sqlite database";
    }
    CHECK_THROWS_AS(GeometryService::fromFile(path), std::runtime_error);
    std::filesystem::remove(path);
}

namespace {

// A fresh directory holding share/geometry/<name>, with SHIPGEOMETRY_ROOT
// pointing at it for the lifetime of the object.
class InstalledGeometry {
   public:
    explicit InstalledGeometry(const std::string& name)
        : m_root{std::filesystem::temp_directory_path() /
                 ("shipgeomsvc_root_" + std::to_string(getpid()))} {
        std::filesystem::create_directories(m_root / "share" / "geometry");
        std::ofstream{file(name)} << "placeholder";
        // NOLINTNEXTLINE(concurrency-mt-unsafe): single-threaded test setup
        setenv("SHIPGEOMETRY_ROOT", m_root.c_str(), 1);
    }
    ~InstalledGeometry() {
        // NOLINTNEXTLINE(concurrency-mt-unsafe): single-threaded test teardown
        unsetenv("SHIPGEOMETRY_ROOT");
        std::filesystem::remove_all(m_root);
    }
    InstalledGeometry(const InstalledGeometry&) = delete;
    InstalledGeometry& operator=(const InstalledGeometry&) = delete;
    InstalledGeometry(InstalledGeometry&&) = delete;
    InstalledGeometry& operator=(InstalledGeometry&&) = delete;

    [[nodiscard]] std::filesystem::path file(const std::string& name) const {
        return m_root / "share" / "geometry" / name;
    }
    [[nodiscard]] const std::filesystem::path& root() const { return m_root; }

   private:
    std::filesystem::path m_root;
};

// Changes the working directory for the lifetime of the object.
class WorkingDirectory {
   public:
    explicit WorkingDirectory(const std::filesystem::path& path)
        : m_previous{std::filesystem::current_path()} {
        std::filesystem::current_path(path);
    }
    ~WorkingDirectory() {
        std::error_code ignored;
        std::filesystem::current_path(m_previous, ignored);
    }
    WorkingDirectory(const WorkingDirectory&) = delete;
    WorkingDirectory& operator=(const WorkingDirectory&) = delete;
    WorkingDirectory(WorkingDirectory&&) = delete;
    WorkingDirectory& operator=(WorkingDirectory&&) = delete;

   private:
    std::filesystem::path m_previous;
};

}  // namespace

TEST_CASE("ResolveGeometryDbPath.ExistingPathIsReturnedAsGiven", "[geometry_service]") {
    const InstalledGeometry installed{"installed.db"};
    const auto path = installed.file("installed.db");
    CHECK(SHiP::resolveGeometryDbPath(path) == path);
}

TEST_CASE("ResolveGeometryDbPath.BareNameIsFoundInTheInstalledGeometry", "[geometry_service]") {
    const InstalledGeometry installed{"installed.db"};
    CHECK(SHiP::resolveGeometryDbPath("installed.db") == installed.file("installed.db"));
}

TEST_CASE("ResolveGeometryDbPath.MissingBareNameThrows", "[geometry_service]") {
    const InstalledGeometry installed{"installed.db"};
    CHECK_THROWS_WITH(SHiP::resolveGeometryDbPath("other.db"),
                      ContainsSubstring("'other.db' (no such file)") &&
                          ContainsSubstring("Also tried '" + installed.file("other.db").string() +
                                            "' from SHIPGEOMETRY_ROOT (no such file)"));
}

TEST_CASE("ResolveGeometryDbPath.MissingPathWithDirectoryDoesNotFallBack", "[geometry_service]") {
    // The file name exists in the installed geometry, but the path names a
    // different, missing file.
    const InstalledGeometry installed{"installed.db"};
    CHECK_THROWS_WITH(SHiP::resolveGeometryDbPath("mistyped/installed.db"),
                      ContainsSubstring("not looked up in SHIPGEOMETRY_ROOT"));
}

TEST_CASE("ResolveGeometryDbPath.EmptyRootCountsAsUnset", "[geometry_service]") {
    // With an empty root, the lookup would become share/geometry/<name> in
    // the working directory, where this test puts a file of that name.
    const InstalledGeometry installed{"installed.db"};
    const WorkingDirectory cwd{installed.root()};
    // NOLINTNEXTLINE(concurrency-mt-unsafe): single-threaded test setup
    setenv("SHIPGEOMETRY_ROOT", "", 1);
    CHECK_THROWS_WITH(SHiP::resolveGeometryDbPath("installed.db"),
                      ContainsSubstring("SHIPGEOMETRY_ROOT is empty"));
}

TEST_CASE("ResolveGeometryDbPath.EmptyPathThrows", "[geometry_service]") {
    // Appending an empty path would name the installed geometry directory.
    const InstalledGeometry installed{"installed.db"};
    CHECK_THROWS_WITH(SHiP::resolveGeometryDbPath(""), ContainsSubstring("the path is empty"));
}

TEST_CASE("ResolveGeometryDbPath.UnsetRootIsReported", "[geometry_service]") {
    // NOLINTNEXTLINE(concurrency-mt-unsafe): single-threaded test setup
    unsetenv("SHIPGEOMETRY_ROOT");
    CHECK_THROWS_WITH(SHiP::resolveGeometryDbPath("absent.db"),
                      ContainsSubstring("SHIPGEOMETRY_ROOT is not set"));
}

TEST_CASE("ResolveGeometryDbPath.DirectoryIsNotADatabase", "[geometry_service]") {
    const InstalledGeometry installed{"installed.db"};
    const WorkingDirectory cwd{installed.root()};
    // A directory of the same name in the working directory does not hide the
    // installed file.
    std::filesystem::create_directory(installed.root() / "installed.db");
    CHECK(SHiP::resolveGeometryDbPath("installed.db") == installed.file("installed.db"));
    // Nor is an installed directory accepted.
    std::filesystem::create_directory(installed.file("directory.db"));
    CHECK_THROWS_WITH(SHiP::resolveGeometryDbPath("directory.db"),
                      ContainsSubstring("(not a regular file)"));
}

TEST_CASE("ResolveGeometryDbPath.UncheckableBareNameDoesNotFallBack", "[geometry_service]") {
    // A symlink loop in the working directory cannot be checked; it may be
    // the file meant, so the installed file of that name is not used.
    // (A loop rather than a permission error, which root would bypass.)
    const InstalledGeometry installed{"installed.db"};
    const WorkingDirectory cwd{installed.root()};
    std::filesystem::create_symlink("installed.db", installed.root() / "installed.db");
    CHECK_THROWS_WITH(SHiP::resolveGeometryDbPath("installed.db"),
                      ContainsSubstring("The installed geometry was not searched"));
}

TEST_CASE("ResolveGeometryDbPath.BareNameThroughAFileDoesNotFallBack", "[geometry_service]") {
    // A symlink that runs through a regular file fails with ENOTDIR, which
    // the standard library reports as not found. It is still a name that
    // could not be checked, so the installed file is not used.
    const InstalledGeometry installed{"installed.db"};
    const WorkingDirectory cwd{installed.root()};
    std::ofstream{installed.root() / "regular_file"} << "not a directory";
    std::filesystem::create_symlink("regular_file/child", installed.root() / "installed.db");
    CHECK_THROWS_WITH(SHiP::resolveGeometryDbPath("installed.db"),
                      ContainsSubstring("The installed geometry was not searched"));
}
