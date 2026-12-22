#pragma once
#include "window.hpp"
#include "../api/workspace_actions.hpp"
#include "../offline/queue.hpp"
#include <filesystem>
namespace lfc::desktop {
struct FixtureConfig {
    std::string console_origin,logistics_origin,offline_origin;
    api::Scope scope;
    std::int64_t epoch,created_ms;
    std::filesystem::path cache_root;
};
FixtureConfig load_fixture(const std::filesystem::path&);
int run_fixture_workspace(Application&,FixtureConfig);
}
