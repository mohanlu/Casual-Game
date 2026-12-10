#pragma once

#include "zombie/zombie.h"
#include <vector>

namespace zombie {

class ZombieGroup {
public:
    ZombieGroup() = default;
    ZombieGroup(int spawnLimit, std::uint32_t seed, const arena::Layout& layout);

    void update(Player& player, double deltaTime, const arena::Layout& layout);
    void collectCollisionBounds(std::vector<SDL_FRect>& result) const;
    const std::vector<Zombie>& members() const { return zombies_; }
    Zombie& member(std::size_t index) { return zombies_.at(index); }
    int spawnedCount() const { return spawnedCount_; }
    int killedCount() const { return spawnedCount_ - static_cast<int>(zombies_.size()); }

private:
    void spawn(SDL_FPoint position);
    bool trySpawn(const Player& player, const arena::Layout& layout);
    void separate(const arena::Layout& layout, const SDL_FRect& playerBounds);

    std::vector<Zombie> zombies_;
    std::mt19937 spawnRandom_;
    int spawnLimit_ = 0;
    int spawnedCount_ = 0;
    double spawnWait_ = 0;
};

} // namespace zombie
