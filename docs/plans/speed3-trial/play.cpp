// What a step costs in the app: its worker on a world, every picture taken at once, no window.
// usage: play WORLD CONFIG PICTURES. Built by hand against one build's libraries:
//   c++ -O3 -DLM_HUGE_PAGES=1 -std=c++20 -ffp-contract=off -Isrc docs/plans/speed3-trial/play.cpp \
//     src/core/huge_pages.cpp build/release/src/{session,detail,io,sim,core}/*.a -lpthread
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <thread>
#include "io/config.hpp"
#include "session/sim_thread.hpp"
int main(int, char** a) {
    using C = std::chrono::steady_clock;
    const lm::Config config = lm::load_config(a[2]);
    lm::SimThread sim;
    sim.load(a[1], config);
    lm::SimUpdate u;
    while (!(u = sim.poll()).new_map) { if (u.error) { puts(u.error->c_str()); return 1; } std::this_thread::sleep_for(std::chrono::milliseconds(5)); }
    sim.adopt(std::move(u.new_map->world));
    u.new_map.reset();
    sim.play(lm::run_settings(config));
    const auto t0 = C::now();
    const int n = std::atoi(a[3]);
    for (int got = 0; got < n;) {
        u = sim.poll();
        if (u.error) { puts(u.error->c_str()); return 1; }
        if (u.picture) {
            ++got;
            printf("steps %lld  at %.2f s  step %.2f  copy %.2f  water %.2f\n", (long long)u.picture->steps,
                   std::chrono::duration<double>(C::now() - t0).count(), u.picture->step_s, u.picture->copy_s, u.picture->water_s);
            fflush(stdout);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    sim.pause();
}
