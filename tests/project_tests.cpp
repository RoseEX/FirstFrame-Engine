#include "core/version.hpp"
#include "project/project.hpp"

#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <random>
#include <stdexcept>

namespace {
namespace fs = std::filesystem;
using namespace firstframe;

struct ProjectFixture {
    fs::path root = fs::temp_directory_path() /
        ("firstframe-test-" + std::to_string(std::random_device{}()));
    fs::path manifest = root / path_from_utf8("fight-\xc3\xa9.ffproject");

    ProjectFixture() {
        if (!fs::create_directory(root)) {
            throw std::runtime_error("Could not create fixture directory.");
        }
    }

    ~ProjectFixture() {
        std::error_code ignored;
        fs::remove_all(root, ignored);
    }

    std::string read() const {
        std::ifstream input(manifest, std::ios::binary);
        return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
    }
};
}

TEST_CASE_METHOD(ProjectFixture, "Create, save and reopen a project at a Unicode path") {
    auto project = create_project(manifest, "Training Room");
    REQUIRE(load_project(manifest).id == project.id);
    project.name = "Practice Stage";
    save_project(manifest, project);
    const auto reopened = load_project(manifest);
    CHECK(reopened.id == project.id);
    CHECK(reopened.name == "Practice Stage");
    CHECK(path_from_utf8(path_to_utf8(manifest)) == manifest);
}

TEST_CASE_METHOD(ProjectFixture, "Saving preserves unknown schema fields") {
    auto project = create_project(manifest, "Original");
    auto document = read();
    document.insert(document.find('{') + 1, R"("futureField":{"updated":true},)");
    std::ofstream(manifest) << document;
    project.name = "Updated";
    save_project(manifest, project);
    CHECK(read().find("futureField") != std::string::npos);
    CHECK(load_project(manifest).name == "Updated");
}

TEST_CASE_METHOD(ProjectFixture, "Failed operations preserve the existing project") {
    auto project = create_project(manifest, "Original");
    const auto original = read();
    CHECK_THROWS(create_project(manifest, "Another"));
    project.name.clear();
    CHECK_THROWS(save_project(manifest, project));
    project.name = "Updated";
    project.id.assign(32, 'f');
    CHECK_THROWS(save_project(manifest, project));
    CHECK_THROWS(create_project(root / "absent" / "new.ffproject", "Another"));
    CHECK(read() == original);
    CHECK(std::distance(fs::directory_iterator(root), fs::directory_iterator()) == 1);
}

TEST_CASE_METHOD(ProjectFixture, "Malformed and unsupported files are protected") {
    auto project = create_project(manifest, "Original");
    for (const std::string_view invalid : {"{bad", R"({"schemaVersion":2})",
              R"({"schemaVersion":1.0})", R"({"schemaVersion":1,"id":5,"name":"Bad"})"}) {
        std::ofstream(manifest, std::ios::binary) << invalid;
        CHECK_THROWS(load_project(manifest));
        CHECK_THROWS(save_project(manifest, project));
        CHECK(read() == invalid);
    }
}

TEST_CASE("The build exposes its FirstFrame version") {
    CHECK(version() == std::string_view{FIRSTFRAME_EXPECTED_VERSION});
}
