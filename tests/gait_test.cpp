#include "../gait.h"
#include <cmath>
#include <iostream>
#include <stdexcept>

void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

int main() {
    try {
        constexpr double dt = 0.001;
        auto previous = animation::walk(0);
        for (int sample = 1; sample <= 8000; ++sample) {
            auto now = animation::walk(sample*dt);
            require(now.bodyZ >= previous.bodyZ, "body moves backward");
            for (double offset : {0.0, 0.5}) {
                auto a = animation::paw(previous.cycles, offset);
                auto b = animation::paw(now.cycles, offset);
                require(b.worldZ >= a.worldZ-1e-12, "paw travels backward in world space");
                require(b.lift >= 0 && b.lift <= 0.14, "paw penetrates floor or lifts too high");
                if (a.lift == 0 && b.lift == 0)
                    require(std::abs(b.worldZ-a.worldZ) < 1e-12, "planted paw slides");
                require(std::abs(b.worldZ-a.worldZ) < 0.002, "paw position jumps");
                require(std::abs(b.lift-a.lift) < 0.002, "paw height jumps");
                if (sample*dt >= animation::walkDuration)
                    require(b.lift == 0, "paw stays in the air after stopping");
            }
            previous = now;
        }
        require(std::abs(animation::walk(8).bodyZ-animation::walk(0).bodyZ-1.6)<1e-12,
                "dog does not advance the intended distance");
        require(animation::walk(4.7).bodyZ == animation::walk(8).bodyZ,
                "body drifts after stopping");
        // The same foothold must be continuous at liftoff, landing, and wrap.
        for (double boundary : {0.5, 1.0, 1.5, 4.0}) {
            auto a = animation::paw(boundary-1e-8, 0);
            auto b = animation::paw(boundary+1e-8, 0);
            require(std::abs(a.worldZ-b.worldZ)<1e-7, "discontinuous foothold transition");
        }
        std::cout << "Forward travel, planted feet, swing continuity, and stopping verified.\n";
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
