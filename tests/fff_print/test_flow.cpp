#include <catch2/catch_all.hpp>

#include <cmath>
#include <numeric>
#include <sstream>

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include "test_helpers.hpp" // get access to init_print, etc

#include "libslic3r/Config.hpp"
#include "libslic3r/Flow.hpp"
#include "libslic3r/Model.hpp"
#include "libslic3r/Print.hpp"
#include "libslic3r/PrintConfig.hpp"
#include "libslic3r/libslic3r.h"

using namespace Slic3r;

/// Test the expected behavior for auto-width,
/// spacing, etc
SCENARIO("Flow math for non-bridges", "[Flow]") {
    GIVEN("Nozzle Diameter of 0.4, a desired width of 1mm and layer height of 0.5") {
        ConfigOptionFloatOrPercent	width(1.0, false);
        float nozzle_diameter	= 0.4f;
        float layer_height		= 0.4f;

        // Spacing for non-bridges is has some overlap
        THEN("External perimeter flow has spacing fixed to 1.125 * nozzle_diameter") {
            auto flow = Flow::new_from_config_width(frExternalPerimeter, ConfigOptionFloatOrPercent(0, false), nozzle_diameter, layer_height);
            REQUIRE(flow.spacing() == Catch::Approx(1.125 * nozzle_diameter - layer_height * (1.0 - PI / 4.0)));
        }

        THEN("Internal perimeter flow has spacing fixed to 1.125 * nozzle_diameter") {
            auto flow = Flow::new_from_config_width(frPerimeter, ConfigOptionFloatOrPercent(0, false), nozzle_diameter, layer_height);
            REQUIRE(flow.spacing() == Catch::Approx(1.125 *nozzle_diameter - layer_height * (1.0 - PI / 4.0)));
        }
        THEN("Spacing for supplied width is 0.8927f") {
            auto flow = Flow::new_from_config_width(frExternalPerimeter, width, nozzle_diameter, layer_height);
            REQUIRE(flow.spacing() == Catch::Approx(width.value - layer_height * (1.0 - PI / 4.0)));
            flow = Flow::new_from_config_width(frPerimeter, width, nozzle_diameter, layer_height);
            REQUIRE(flow.spacing() == Catch::Approx(width.value - layer_height * (1.0 - PI / 4.0)));
        }
    }
    /// Check the min/max
    GIVEN("Nozzle Diameter of 0.25") {
        float nozzle_diameter	= 0.25f;
        float layer_height		= 0.5f;
        WHEN("layer height is set to 0.2") {
            layer_height = 0.15f;
            THEN("Max width is set.") {
                auto flow = Flow::new_from_config_width(frPerimeter, ConfigOptionFloatOrPercent(0, false), nozzle_diameter, layer_height);
                REQUIRE(flow.width() == Catch::Approx(1.125 * nozzle_diameter));
            }
        }
        WHEN("Layer height is set to 0.25") {
            layer_height = 0.25f;
            THEN("Min width is set.") {
                auto flow = Flow::new_from_config_width(frPerimeter, ConfigOptionFloatOrPercent(0, false), nozzle_diameter, layer_height);
                REQUIRE(flow.width() == Catch::Approx(1.125 * nozzle_diameter));
            }
        }
    }

#if 0
    /// Check for an edge case in the maths where the spacing could be 0; original
    /// math is 0.99. Slic3r issue #4654
    GIVEN("Input spacing of 0.414159 and a total width of 2") {
        double in_spacing = 0.414159;
        double total_width = 2.0;
        auto flow = Flow::new_from_spacing(1.0, 0.4, 0.3);
        WHEN("solid_spacing() is called") {
            double result = flow.solid_spacing(total_width, in_spacing);
            THEN("Yielded spacing is greater than 0") {
                REQUIRE(result > 0);
            }
        }
    }
#endif    

}

/// Spacing, width calculation for bridge extrusions
SCENARIO("Flow math for bridges", "[Flow]") {
    GIVEN("Nozzle Diameter of 0.4, a desired width of 1mm and layer height of 0.5") {
		float nozzle_diameter	= 0.4f;
		float bridge_flow		= 1.0f;
        WHEN("Flow role is frExternalPerimeter") {
            auto flow = Flow::bridging_flow(nozzle_diameter * sqrt(bridge_flow), nozzle_diameter);
            THEN("Bridge width is same as nozzle diameter") {
                REQUIRE(flow.width() == Catch::Approx(nozzle_diameter));
            }
            THEN("Bridge spacing is same as nozzle diameter + BRIDGE_EXTRA_SPACING") {
                REQUIRE(flow.spacing() == Catch::Approx(nozzle_diameter + BRIDGE_EXTRA_SPACING));
            }
        }
    }
}

TEST_CASE("A flow ratio scales the cross-section of a line", "[Flow][Regression]")
{
    // At 0.2 mm layers a 0.2 mm line can't get narrower, so a ratio below 1 turns it into a round strand.
    // A 0.3 mm line narrows instead, and a ratio above 1 grows the line.
    const auto [width, ratio] = GENERATE(table<float, double>({ { 0.2f, 0.95 }, { 0.2f, 0.5 }, { 0.3f, 0.95 }, { 0.2f, 1.2 } }));
    const Flow flow(width, 0.2f, 0.2f);

    CHECK_THAT(flow.with_flow_ratio(ratio).mm3_per_mm(), Catch::Matchers::WithinRel(ratio * flow.mm3_per_mm(), 1e-4));
}

namespace {

// A two-head toolchanger: a 0.4 mm nozzle on extruder 1 and a 0.6 mm nozzle on extruder 2, whose walls and
// supports print on extruder 2. The process line widths are in mm, sized for the 0.4 mm nozzle.
DynamicPrintConfig two_nozzle_config(const std::string &extruder_line_width)
{
    DynamicPrintConfig config = Test::multifilament_config(2, {
        {"nozzle_diameter", "0.4,0.6"},
        {"printer_extruder_id", "1,2"},
        {"printer_extruder_variant", "Direct Drive Standard,Direct Drive Standard"},
        {"extruder_printable_height", "0,0"},
        {"filament_self_index", "1,2"},
        {"single_extruder_multi_material", 0},
        {"enable_prime_tower", 0},
        {"layer_height", 0.2},
        {"initial_layer_print_height", 0.2},
        {"outer_wall_line_width", "0.42"},
        {"support_line_width", "0.42"},
        {"outer_wall_filament_id", 2},
        {"support_filament", 2},
        {"support_interface_filament", 2},
        {"enable_support", 1},
    });
    config.set_deserialize_strict({{"extruder_line_width", extruder_line_width}});
    Test::size_flush_to_nozzles(config);
    return config;
}

} // namespace

TEST_CASE("An extruder's line width replaces the process width for the features it prints", "[Flow]")
{
    const auto [extruder_line_width, expected_width] = GENERATE(table<std::string, float>({
        {"0%,0%", 0.42f},    // unset: the process width, in mm
        {"0%,100%", 0.6f},   // 100% of extruder 2's 0.6 mm nozzle
        {"100%,0%", 0.42f},  // extruder 1's width doesn't touch extruder 2's features
    }));
    INFO(extruder_line_width);
    Print print;
    Model model;
    Test::init_print({Test::cube(20)}, print, model, two_nozzle_config(extruder_line_width));
    const PrintObject &object = *print.objects().front();

    CHECK_THAT(object.printing_region(0).flow(object, frExternalPerimeter, 0.2, false).width(),
               Catch::Matchers::WithinAbs(expected_width, 1e-4));
    CHECK_THAT(support_material_flow(&object, 0.2f).width(), Catch::Matchers::WithinAbs(expected_width, 1e-4));
    CHECK_THAT(support_material_interface_flow(&object, 0.2f).width(), Catch::Matchers::WithinAbs(expected_width, 1e-4));
}

TEST_CASE("The first layer keeps the process's first layer line width", "[Flow]")
{
    DynamicPrintConfig config = two_nozzle_config("0%,100%");
    config.set_deserialize_strict({{"initial_layer_line_width", "0.5"}});
    Print print;
    Model model;
    Test::init_print({Test::cube(20)}, print, model, config);
    const PrintObject &object = *print.objects().front();

    CHECK_THAT(object.printing_region(0).flow(object, frExternalPerimeter, 0.2, true).width(), Catch::Matchers::WithinAbs(0.5, 1e-4));
    CHECK_THAT(support_material_1st_layer_flow(&object, 0.2f).width(), Catch::Matchers::WithinAbs(0.5, 1e-4));
}

TEST_CASE("Recommended nozzle settings scale with the nozzle diameter", "[Flow]")
{
    const auto [diameter, width, speed, min_layer, max_layer, restart] = GENERATE(table<double, double, double, double, double, double>({
        {0.25, 110., 70., 0.05, 0.19, 0.25},
        {0.4, 105., 100., 0.08, 0.30, 0.40},
        {0.6, 105., 100., 0.12, 0.45, 0.60},
        {0.8, 105., 80., 0.16, 0.60, 0.80},
    }));
    INFO(diameter);
    const RecommendedNozzleSettings rec = recommended_nozzle_settings(diameter);
    CHECK_THAT(rec.line_width_percent, Catch::Matchers::WithinAbs(width, 1e-9));
    CHECK_THAT(rec.speed_factor_percent, Catch::Matchers::WithinAbs(speed, 1e-9));
    CHECK_THAT(rec.min_layer_height, Catch::Matchers::WithinAbs(min_layer, 1e-9));
    CHECK_THAT(rec.max_layer_height, Catch::Matchers::WithinAbs(max_layer, 1e-9));
    CHECK_THAT(rec.toolchange_restart_extra, Catch::Matchers::WithinAbs(restart, 1e-9));
    // The range must hold the layer heights the nozzle is normally sliced at: half its diameter.
    CHECK(rec.min_layer_height < diameter / 2);
    CHECK(rec.max_layer_height > diameter / 2);
}
