#include <cstdint>
#include <exception>
#include <optional>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "session/failure.hpp"
#include "session/messages.hpp"
#include "sim/depressions.hpp"
#include "sim/diffusion.hpp"
#include "sim/erosion.hpp"
#include "sim/flow.hpp"
#include "sim/lakes.hpp"
#include "test_worlds.hpp"

namespace {

// Erosion that cannot settle, on the channel of test_deposition.cpp: every cell's whole
// flux is put down at once.
void erode_without_settling() {
    std::vector<double> profile;
    for (int i = 0; i < 200; ++i) {
        profile.push_back(100.0 + i);
    }
    const lm::World world = profile_world(profile);
    const lm::Field2D<double> ground = world.elevation();
    const lm::DepressionFill fill = lm::fill_depressions(ground, west_outlet);
    const lm::FlowRouting routing = lm::route_flow(ground, fill);
    lm::Field2D<double> area(200, 3, 100.0);
    area.fill(1.0);
    lm::Field2D<std::uint32_t> cells(200, 3, 100.0);
    cells.fill(1);
    lm::RawVector<double> q_in;
    lm::LakeGroups no_lakes;
    lm::Field2D<double> surface = ground;
    const lm::ErosionLaw law{.k_dt = 100.0, .m = 0.0, .n = 1.0, .g = 10.0,
                             .k_dt_sediment = 100.0, .g_sediment = 10.0};
    lm::erode_and_deposit(surface, ground, world.sediment, fill, routing, area, cells, law, q_in,
                          no_lakes);
}

}  // namespace

TEST_CASE("a refused step is told in plain words", "[session][messages]") {
    const std::string paused = "Play paused because the app refused a step";
    const auto rivers = lm::failure_of("Step", erode_without_settling);
    REQUIRE(rivers);
    lm::PlainMessage message = lm::plain_words(*rivers);
    CHECK(message.title == paused);
    CHECK(message.advice == "Sediment in the rivers did not settle. Try a shorter step or lower "
                            "\"drop load on rock\" or \"drop load on sediment\" in Processes.");

    const auto soil = lm::failure_of("Step", [] { lm::diffusion_substeps(1e9, 1.0); });
    REQUIRE(soil);
    message = lm::plain_words(*soil);
    CHECK(message.title == paused);
    CHECK(message.advice == "Soil creeps too fast for this step. Try a shorter step or lower "
                            "\"soil creeps downhill\" in Processes.");

    message = lm::plain_words("Step failed: the rock ledger does not balance");
    CHECK(message.title == paused);
    CHECK(message.advice == "the rock ledger does not balance");
}

TEST_CASE("other messages keep their words", "[session][messages]") {
    lm::PlainMessage message = lm::plain_words("Opening the saved world failed: no file");
    CHECK(message.title == "Opening the saved world failed");
    CHECK(message.advice == "no file");
    message = lm::plain_words("opened a\nedges where water leaves: b");
    CHECK(message.title == "opened a");
    CHECK(message.advice == "edges where water leaves: b");
    message = lm::plain_words("new map ready");
    CHECK(message.title == "new map ready");
    CHECK(message.advice.empty());
}

TEST_CASE("good news goes, a problem stays, short work is not mentioned",
          "[session][messages]") {
    const auto problem = [](double age_s) {
        return lm::message_visible({.problem = true, .work = false, .age_s = age_s});
    };
    const auto news = [](double age_s) {
        return lm::message_visible({.problem = false, .work = false, .age_s = age_s});
    };
    const auto work = [](double age_s) {
        return lm::message_visible({.problem = false, .work = true, .age_s = age_s});
    };
    CHECK(problem(0.0));
    CHECK(problem(3600.0));
    CHECK(news(0.0));
    CHECK(news(3.9));
    CHECK_FALSE(news(4.1));
    CHECK_FALSE(work(0.0));
    CHECK_FALSE(work(0.3));
    CHECK(work(0.5));
    CHECK(work(60.0));
}

TEST_CASE("the 3D view's corner says what is not to scale", "[session][messages]") {
    CHECK(lm::scale_text(2.0, lm::Look::scenic) == "heights 2x, rivers wider");
    CHECK(lm::scale_text(1.5, std::nullopt) == "heights 1.5x");
    CHECK(lm::scale_text(1.0, lm::Look::scenic) == "rivers wider");
    CHECK(lm::scale_text(1.0, lm::Look::accurate) == "true to scale");
    CHECK(lm::scale_text(1.0, std::nullopt) == "true to scale");
}
