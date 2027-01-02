// How long opening and saving a world takes, without a window.
// usage: io WORLD CONFIG FOLDER TIMES (measure.sh builds and runs it)
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include "io/config.hpp"
#include "io/snapshot.hpp"
#include "session/map_data.hpp"
#include "session/world_files.hpp"
int main(int, char** a) {
    using C = std::chrono::steady_clock;
    const auto s = [](C::time_point t) { return std::chrono::duration<double>(C::now() - t).count(); };
    const lm::Config config = lm::load_config(a[2]);
    for (int k = 0; k < std::atoi(a[4]); ++k) {
        auto t = C::now();
        { const auto snap = lm::read_snapshot(a[1]); }
        const double read = s(t);
        t = C::now();
        const auto loaded = lm::load_map(a[1], config);
        const double open = s(t);
        t = C::now();
        const auto path = lm::write_world(loaded.map, a[3], "t");
        const double save = s(t);
        std::filesystem::remove(path);
        printf("read %.2f  open with its water %.2f  save %.2f\n", read, open, save);
        fflush(stdout);
    }
}
