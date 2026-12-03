#include "zombie/windows.h"
#include <iostream>
#include <string_view>

int main(int argc, char* argv[]) {
    std::optional<std::uint32_t> seed;
    if (argc == 3 && std::string_view(argv[1]) == "--seed") {
        seed = zombie::arena::parseSeed(argv[2]);
    }
    if (argc != 1 && !seed) {
        std::cerr << "Usage: ZombieGame [--seed 0..4294967295]\n";
        return 1;
    }
    zombie::Windows window(seed);
    return window.run();
}
