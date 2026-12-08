#include "zombie/zombie_group.h"
#include "zombie/player.h"
#include <algorithm>
#include <array>
#include <utility>

namespace zombie {
namespace {
constexpr int openingRows = 3;
constexpr int openingRowHeight = arena::zombieSpawnArea.h / openingRows;
constexpr int openingRowInset = 16;
constexpr int spawnPositionStep = 4;
constexpr std::array<std::pair<int, int>, 2> openingColumns{{{620, 748}, {780, 860}}};
constexpr double spawnInterval = 8;
constexpr double blockedSpawnRetry = 0.5;

bool overlaps(const SDL_FRect& first, const SDL_FRect& second) {
    SDL_FRect area;
    return SDL_GetRectIntersectionFloat(&first, &second, &area) && area.w > 0 && area.h > 0;
}

float push(Zombie& actor, SDL_FPoint direction, float distance, const arena::Layout& layout, arena::SolidActors actors) {
    const auto from = actor.position();
    const auto to = layout.move(from, actor.size(), {direction.x * distance, direction.y * distance}, actors);
    actor.setPosition(to);
    return (to.x - from.x) * direction.x + (to.y - from.y) * direction.y;
}

bool separatePair(Zombie& first, Zombie& second, const arena::Layout& layout, arena::SolidActors actors) {
    const auto a = first.collisionBounds();
    const auto b = second.collisionBounds();
    SDL_FRect overlap;
    if (!SDL_GetRectIntersectionFloat(&a, &b, &overlap) || overlap.w <= 0 || overlap.h <= 0) { return false; }
    const bool horizontal = overlap.w <= overlap.h;
    const auto direction = horizontal ? SDL_FPoint{a.x <= b.x ? 1.0f : -1.0f, 0}
        : SDL_FPoint{0, a.y <= b.y ? 1.0f : -1.0f};
    const SDL_FPoint opposite{-direction.x, -direction.y};
    const float distance = horizontal ? overlap.w : overlap.h;

    // 平摊交叠距离。一方被挡住时，另一方承担余量。
    const float firstPush = push(first, opposite, distance / 2, layout, actors);
    const float secondPush = push(second, direction, distance - firstPush, layout, actors);
    const float remaining = distance - firstPush - secondPush;
    if (remaining > 0) { push(first, opposite, remaining, layout, actors); }
    return true;
}
} // namespace

ZombieGroup::ZombieGroup(int spawnLimit, std::uint32_t seed, const arena::Layout& layout)
    : spawnRandom_(seed), spawnLimit_(spawnLimit), spawnWait_(spawnInterval) {
    if (spawnLimit_ <= 0) { return; }
    zombies_.reserve(static_cast<std::size_t>(spawnLimit_));
    constexpr SDL_FPoint size{Zombie::bodySize, Zombie::bodySize};
    std::vector<SDL_FPoint> available;
    // 每块区域独立选点。区域之间的间隔大于碰撞框，开局时不会挤在一起。
    for (int row = 0; row < openingRows; ++row) {
        const int top = arena::zombieSpawnArea.y + row * openingRowHeight + openingRowInset;
        const int bottom = top + openingRowHeight - 2 * openingRowInset;
        for (const auto& [left, right] : openingColumns) {
            if (spawnedCount_ >= spawnLimit_) { return; }
            available.clear();
            for (int y = top; y <= bottom; y += spawnPositionStep) {
                for (int x = left; x <= right; x += spawnPositionStep) {
                    const SDL_FPoint position{static_cast<float>(x), static_cast<float>(y)};
                    if (layout.canOccupy(position, size)) { available.push_back(position); }
                }
            }
            if (!available.empty()) { spawn(available[spawnRandom_() % available.size()]); }
        }
    }
}

void ZombieGroup::spawn(SDL_FPoint position) {
    zombies_.emplace_back(position, ZombieType::basic, ZombieAttributes{}, spawnRandom_());
    ++spawnedCount_;
}

bool ZombieGroup::trySpawn(const Player& player, const arena::Layout& layout) {
    constexpr float side = Zombie::bodySize;
    constexpr auto area = arena::zombieSpawnArea;
    constexpr unsigned columns = area.w / spawnPositionStep;
    constexpr unsigned pointCount = columns * (area.h / spawnPositionStep);
    const auto playerBounds = player.collisionBounds();
    auto spawnAt = [&](unsigned index) {
        const SDL_FPoint center{static_cast<float>(area.x + static_cast<int>(index % columns) * spawnPositionStep),
            static_cast<float>(area.y + static_cast<int>(index / columns) * spawnPositionStep)};
        const SDL_FRect hitbox{center.x - side / 2, center.y - side / 2, side, side};
        if (!layout.canOccupy(center, {side, side}) || overlaps(hitbox, playerBounds)) { return false; }
        const bool occupied = std::any_of(zombies_.begin(), zombies_.end(), [&](const Zombie& enemy) {
            const auto bounds = enemy.collisionBounds();
            return overlaps(hitbox, bounds);
        });
        if (occupied) { return false; }
        spawn(center);
        return true;
    };

    for (int attempt = 0; attempt < 32; ++attempt) {
        if (spawnAt(spawnRandom_() % pointCount)) { return true; }
    }
    // 拥挤时检查剩余空间，避免碰巧只抽到被占用的位置。
    const auto start = spawnRandom_() % pointCount;
    for (unsigned offset = 0; offset < pointCount; ++offset) {
        if (spawnAt((start + offset) % pointCount)) { return true; }
    }
    return false;
}

void ZombieGroup::collectCollisionBounds(std::vector<SDL_FRect>& result) const {
    result.clear();
    for (const auto& enemy : zombies_) {
        if (enemy.health() > 0) { result.push_back(enemy.collisionBounds()); }
    }
}

void ZombieGroup::separate(const arena::Layout& layout, const SDL_FRect& playerBounds) {
    const arena::SolidActors actors{&playerBounds, 1};
    // 再扫一遍以处理第一次推开造成的相邻挤压。
    for (int pass = 0; pass < 2; ++pass) {
        bool overlapped = false;
        for (std::size_t i = 0; i < zombies_.size(); ++i) {
            for (std::size_t j = i + 1; j < zombies_.size(); ++j) {
                if (separatePair(zombies_[i], zombies_[j], layout, actors)) { overlapped = true; }
            }
        }
        if (!overlapped) { break; }
    }
}

void ZombieGroup::update(Player& player, double deltaTime, const arena::Layout& layout) {
    if (player.health() == 0 || deltaTime <= 0) { return; }
    zombies_.erase(std::remove_if(zombies_.begin(), zombies_.end(), [](const Zombie& enemy) {
        return enemy.health() == 0;
    }), zombies_.end());
    for (auto& enemy : zombies_) {
        enemy.updateAgainst(player, deltaTime, layout);
        if (player.health() == 0) { return; }
    }
    separate(layout, player.collisionBounds());

    if (spawnedCount_ >= spawnLimit_) { return; }
    spawnWait_ -= deltaTime;
    if (spawnWait_ <= 1e-12) { spawnWait_ = trySpawn(player, layout) ? spawnInterval : blockedSpawnRetry; }
}

} // namespace zombie
