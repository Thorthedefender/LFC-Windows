#pragma once
#include "window.hpp"
#include "../api/workspace_actions.hpp"
#include "../offline/queue.hpp"
#include <filesystem>
#include "../bench/bench_import.hpp"
#include "../account/session.hpp"
namespace lfc::desktop {
struct FixtureConfig {
    std::string console_origin,logistics_origin,offline_origin;
    api::Scope scope;
    std::int64_t epoch,created_ms;
    std::filesystem::path cache_root;
    std::shared_ptr<bench::BenchTls> bench_session{};
    std::shared_ptr<account::Session> account_session{};
};
FixtureConfig load_fixture(const std::filesystem::path&);
FixtureConfig from_bench(std::shared_ptr<bench::BenchTls>);
FixtureConfig from_account(std::shared_ptr<account::Session>);
int run_fixture_workspace(Application&,FixtureConfig);
}
