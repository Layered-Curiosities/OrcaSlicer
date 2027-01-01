#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_message.hpp>
#include <catch2/generators/catch_generators.hpp>
#include "slic3r/GUI/OptionStateRegistry.hpp"
#include "slic3r/GUI/ConfigManipulation.hpp"
#include "libslic3r/PrintConfig.hpp"
#include "libslic3r/Config.hpp"

#include <algorithm>
#include <map>
#include <set>
#include <string>

#include <wx/string.h>

using Slic3r::GUI::OptionStateRegistry;

TEST_CASE("Showing an option preserves its independent editing restriction", "[OptionStateRegistry]")
{
    OptionStateRegistry registry;
    registry.set_visible("option", false, "Hidden reason");
    registry.set_enabled("option", false, "Disabled reason");
    registry.set_visible("option", true);

    CHECK(registry.hidden_reason("option") == nullptr);
    REQUIRE(registry.disabled_reason("option") != nullptr);
    CHECK(*registry.disabled_reason("option") == "Disabled reason");

    registry.set_enabled("option", true);
    CHECK(registry.disabled_reason("option") == nullptr);
}

TEST_CASE("A restriction keeps only the latest reason including an unspecified reason", "[OptionStateRegistry]")
{
    OptionStateRegistry registry;
    registry.set_visible("option", false, "First reason");
    registry.set_visible("option", false, "Latest reason");
    REQUIRE(registry.hidden_reason("option") != nullptr);
    CHECK(*registry.hidden_reason("option") == "Latest reason");

    registry.set_visible("option", false);
    REQUIRE(registry.hidden_reason("option") != nullptr);
    CHECK(registry.hidden_reason("option")->empty());
}

TEST_CASE("Option restrictions belong to one registry and preserve the supplied key", "[OptionStateRegistry]")
{
    OptionStateRegistry first;
    OptionStateRegistry second;
    first.set_visible("option#0", false, "Reason");
    CHECK(first.hidden_reason("option") == nullptr);
    CHECK(first.hidden_reason("option#1") == nullptr);
    CHECK(second.hidden_reason("option#0") == nullptr);

    first.set_enabled("option", false);
    first.clear();
    CHECK(first.hidden_reason("option#0") == nullptr);
    CHECK(first.disabled_reason("option") == nullptr);
}

TEST_CASE("A hidden page keeps its options hidden whatever their rules report", "[OptionStateRegistry]")
{
    OptionStateRegistry registry;
    registry.set_visible("option", false, "Rule reason");
    registry.set_page_hidden("option", true, "Page reason");
    REQUIRE(registry.hidden_reason("option") != nullptr);
    CHECK(*registry.hidden_reason("option") == "Page reason");

    registry.set_visible("option", true);
    registry.clear();
    REQUIRE(registry.hidden_reason("option") != nullptr);
    CHECK(*registry.hidden_reason("option") == "Page reason");

    registry.set_page_hidden("option", false);
    CHECK(registry.hidden_reason("option") == nullptr);
}

TEST_CASE("Showing a hidden page restores the reason its rule recorded", "[OptionStateRegistry]")
{
    OptionStateRegistry registry;
    registry.set_visible("option", false, "Rule reason");
    registry.set_page_hidden("option", true, "Page reason");
    registry.set_page_hidden("option", false);

    REQUIRE(registry.hidden_reason("option") != nullptr);
    CHECK(*registry.hidden_reason("option") == "Rule reason");
}

TEST_CASE("Dependency toggles forward their reasons without requiring page controls", "[OptionStateRegistry]")
{
    OptionStateRegistry registry;
    Slic3r::GUI::ConfigManipulation manipulation(nullptr,
        [&registry](const std::string& key, bool enabled, int, const wxString& reason) {
            registry.set_enabled(key, enabled, reason);
        },
        [&registry](const std::string& key, bool visible, int, const wxString& reason) {
            registry.set_visible(key, visible, reason);
        }, nullptr);

    manipulation.toggle_field("option", false, 2, "Editing reason");
    manipulation.toggle_line("option", false, 2, "Visibility reason");
    REQUIRE(registry.disabled_reason("option") != nullptr);
    CHECK(*registry.disabled_reason("option") == "Editing reason");
    REQUIRE(registry.hidden_reason("option") != nullptr);
    CHECK(*registry.hidden_reason("option") == "Visibility reason");

    manipulation.toggle_field("option", true, 2);
    CHECK(registry.disabled_reason("option") == nullptr);
    CHECK(registry.hidden_reason("option") != nullptr);
    manipulation.toggle_line("option", true, 2);
    CHECK(registry.hidden_reason("option") == nullptr);
}

TEST_CASE("Availability descriptions update when either restriction is removed", "[OptionStateRegistry]")
{
    OptionStateRegistry registry;
    CHECK(registry.description("option").empty());
    registry.set_visible("option", false, "Enable sparse infill.");
    registry.set_enabled("option", false, "Change wall generator.");
    wxString description = registry.description("option");
    CHECK(description.Contains("Enable sparse infill."));
    CHECK(description.Contains("Change wall generator."));

    registry.set_visible("option", true);
    CHECK_FALSE(registry.description("option").Contains("Enable sparse infill."));
    CHECK(registry.description("option").Contains("Change wall generator."));
    registry.set_enabled("option", true);
    CHECK(registry.description("option").empty());

    registry.set_enabled("option", false);
    CHECK_FALSE(registry.description("option").empty());
}

TEST_CASE("SLA dependency rules explain restrictions and clear them when prerequisites change", "[OptionStateRegistry]")
{
    OptionStateRegistry registry;
    Slic3r::GUI::ConfigManipulation manipulation(nullptr,
        [&registry](const std::string& key, bool enabled, int, const wxString& reason) {
            INFO(key);
            if (!enabled)
                CHECK_FALSE(reason.empty());
            registry.set_enabled(key, enabled, reason);
        }, nullptr, nullptr);
    Slic3r::DynamicPrintConfig config;
    config.apply(Slic3r::SLAFullPrintConfig{});
    config.set_key_value("supports_enable", new Slic3r::ConfigOptionBool(false));
    config.set_key_value("pad_enable", new Slic3r::ConfigOptionBool(false));
    config.set_key_value("pad_around_object", new Slic3r::ConfigOptionBool(false));
    manipulation.toggle_print_sla_options(&config);
    REQUIRE(registry.disabled_reason("support_head_width") != nullptr);
    CHECK_FALSE(registry.disabled_reason("support_head_width")->empty());
    REQUIRE(registry.disabled_reason("pad_object_gap") != nullptr);

    config.set_key_value("supports_enable", new Slic3r::ConfigOptionBool(true));
    config.set_key_value("pad_enable", new Slic3r::ConfigOptionBool(true));
    config.set_key_value("pad_around_object", new Slic3r::ConfigOptionBool(true));
    manipulation.toggle_print_sla_options(&config);
    CHECK(registry.disabled_reason("support_head_width") == nullptr);
    CHECK(registry.disabled_reason("pad_object_gap") == nullptr);
    REQUIRE(registry.disabled_reason("support_object_elevation") != nullptr);
    CHECK_FALSE(registry.disabled_reason("support_object_elevation")->empty());

    config.set_key_value("pad_around_object", new Slic3r::ConfigOptionBool(false));
    manipulation.toggle_print_sla_options(&config);
    CHECK(registry.disabled_reason("support_object_elevation") == nullptr);
    REQUIRE(registry.disabled_reason("pad_object_gap") != nullptr);
    CHECK_FALSE(registry.disabled_reason("pad_object_gap")->empty());
}

TEST_CASE("The overhang speed model and the separate overhang speeds take turns", "[OptionStateRegistry][OverhangSpeedModel]")
{
    const std::set<std::string> speeds{"overhang_0_4_speed", "overhang_1_4_speed", "overhang_2_4_speed",
                                       "overhang_3_4_speed", "overhang_4_4_speed", "overhang_totally_speed"};
    const std::set<std::string> model{"enable_overhang_speed_model", "overhang_speed_model"};
    std::set<std::string> hidden, disabled, seen;
    std::set<int> indices;
    std::map<std::string, wxString> reasons;
    const auto record = [&seen, &indices, &reasons](std::set<std::string>& off) {
        return [&seen, &indices, &reasons, &off](const std::string& key, bool on, int index, const wxString& reason) {
            INFO(key);
            if (!on)
                CHECK_FALSE(reason.empty());
            seen.insert(key);
            indices.insert(index);
            if (on)
                off.erase(key);
            else {
                off.insert(key);
                reasons[key] = reason;
            }
        };
    };
    Slic3r::GUI::ConfigManipulation manipulation(nullptr, record(disabled), record(hidden), nullptr);

    // A column for each nozzle variant: the model off and on, then on and off without Slow down for overhang.
    Slic3r::DynamicPrintConfig config;
    config.set_key_value("enable_overhang_speed", new Slic3r::ConfigOptionBoolsNullable{true, true, false, false});
    config.set_key_value("enable_overhang_speed_model",
                         new Slic3r::ConfigOptionBoolsNullable{false, true, true, false});

    const auto toggle = [&manipulation, &config, &indices](int column) {
        INFO("column " << column);
        indices.clear();
        manipulation.toggle_overhang_speed_options(&config, column);
        CHECK(indices == std::set<int>{column});
    };

    // The button of a model that is off is hidden, the speeds it replaces stay in view.
    toggle(0);
    CHECK(hidden == std::set<std::string>{"overhang_speed_model"});
    CHECK(disabled.empty());
    const wxString model_off = reasons["overhang_speed_model"];

    toggle(1);
    CHECK(hidden.empty());
    CHECK(disabled == speeds);

    // Without the slowdown all of them are hidden for that reason alone.
    for (const int column : {2, 3}) {
        INFO("column " << column);
        toggle(column);
        CHECK(hidden == seen);
        CHECK(disabled.empty());
        for (const std::string& key : hidden) {
            INFO(key);
            CHECK(reasons[key] == reasons["enable_overhang_speed_model"]);
        }
        CHECK(reasons["overhang_speed_model"] != model_off);
    }
    std::set<std::string> group{"slowdown_for_curled_perimeters", "allow_overhang_speedup"};
    group.insert(speeds.begin(), speeds.end());
    group.insert(model.begin(), model.end());
    CHECK(seen == group);
}

TEST_CASE("Tree supports of every style but Slim, Strong and Hybrid leave a hollow base without base pattern lines", "[OptionStateRegistry]")
{
    // A tree support of any style but Slim, Strong and Hybrid grows Organic trees: SupportParameters resolves Snug and
    // Grid left with a tree support type to Default, and Default to Organic. Their hollow base prints no lines of the
    // base pattern without a raft, so its spacing is not used.
    const auto [style, organic] = GENERATE(table<const char *, bool>({{"default", true}, {"organic", true},
        {"snug", true}, {"grid", true}, {"tree_slim", false}, {"tree_strong", false}, {"tree_hybrid", false}}));
    CAPTURE(style);
    Slic3r::DynamicPrintConfig config = Slic3r::DynamicPrintConfig::full_print_config();
    config.set_deserialize_strict({{"enable_support", 1}, {"support_type", "tree(auto)"}, {"support_style", style},
        {"support_base_pattern", "default"}, {"raft_layers", 0}});
    CHECK(Slic3r::GUI::ConfigManipulation::base_pattern_spacing_used(config, false) == !organic);
}

TEST_CASE("The spacing of the base pattern is used where Organic supports or a raft print its lines", "[OptionStateRegistry]")
{
    struct Row { const char *name; bool support; const char *pattern; int raft_layers; bool belt; bool used; };
    const Row row = GENERATE(
        Row{"hollow by default", true, "default", 0, false, false},
        Row{"hollow by choice", true, "hollow", 0, false, false},
        Row{"filled with lines", true, "rectilinear", 0, false, true},
        Row{"hollow on a raft of lines", true, "hollow", 1, false, true},
        Row{"hollow on a belt, which prints no raft", true, "hollow", 1, true, false},
        Row{"filled with lines on a belt", true, "rectilinear", 0, true, true},
        Row{"no support", false, "rectilinear", 0, false, false},
        Row{"a raft alone", false, "default", 1, false, true},
        Row{"a raft alone on a belt", false, "default", 1, true, false});
    CAPTURE(row.name);
    Slic3r::DynamicPrintConfig config = Slic3r::DynamicPrintConfig::full_print_config();
    config.set_deserialize_strict({{"enable_support", row.support ? 1 : 0}, {"support_type", "tree(auto)"},
        {"support_style", "organic"}, {"support_base_pattern", row.pattern}, {"raft_layers", row.raft_layers}});
    CHECK(Slic3r::GUI::ConfigManipulation::base_pattern_spacing_used(config, row.belt) == row.used);
}
