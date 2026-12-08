#include "zombie/arena.h"
#include <algorithm>
#include <array>
#include <charconv>
#include <random>
#include <stdexcept>

namespace zombie::arena {
namespace {

constexpr std::array<SDL_FRect, 2> reservedAreas{{
    {playerSpawn.x - tileSize, playerSpawn.y - tileSize, tileSize * 2, tileSize * 2},
    {ammoSpawnArea.x, ammoSpawnArea.y, tileSize * 2, tileSize * 2},
}};

float moveAlongAxis(const std::vector<SDL_FRect>& walls, SolidActors actors, float center, float crossCenter,
    float halfSize, float crossHalfSize, float displacement, bool horizontal) {
    const float lowerEdge = horizontal ? bounds.x : bounds.y;
    const float extent = horizontal ? bounds.w : bounds.h;
    float target = std::clamp(center + displacement, lowerEdge + halfSize, lowerEdge + extent - halfSize);
    auto clipToObstacle = [&](const SDL_FRect& obstacle) {
        const float crossStart = horizontal ? obstacle.y : obstacle.x;
        const float crossEnd = crossStart + (horizontal ? obstacle.h : obstacle.w);
        if (crossCenter <= crossStart - crossHalfSize || crossCenter >= crossEnd + crossHalfSize) {
            return;
        }
        const float start = horizontal ? obstacle.x : obstacle.y;
        const float nearFace = start - halfSize;
        const float farFace = start + (horizontal ? obstacle.w : obstacle.h) + halfSize;
        if (displacement > 0 && center <= nearFace) {
            target = std::min(target, nearFace);
        } else if (displacement < 0 && center >= farFace) {
            target = std::max(target, farFace);
        } else if (center > nearFace && center < farFace) {
            // 已经有重叠时可以从原侧退开，朝障碍中心继续移动会被挡住。
            const float middle = (nearFace + farFace) / 2;
            if ((center < middle && displacement > 0) || (center > middle && displacement < 0)) {
                target = center;
            }
        }
    };
    for (const auto& wall : walls) { clipToObstacle(wall); }
    for (std::size_t i = 0; i < actors.count; ++i) { clipToObstacle(actors.bounds[i]); }
    return target;
}

} // namespace

Layout::Layout(std::uint32_t seed) {
    constexpr int columns = 4;
    constexpr int rows = 2;
    constexpr int sectorWidth = static_cast<int>(bounds.w / tileSize) / columns;
    constexpr int mapRows = static_cast<int>(bounds.h / tileSize);
    std::mt19937 random(seed);
    walls_.reserve(columns * rows);
    std::vector<SDL_FRect> candidates;

    // 每个分区放一段墙，四边各留一格。墙段互不相连，分区之间始终有连续通道。
    for (int row = 0; row < rows; ++row) {
        const int top = row * mapRows / rows;
        const int bottom = (row + 1) * mapRows / rows;
        for (int column = 0; column < columns; ++column) {
            const int left = column * sectorWidth;
            const int right = left + sectorWidth;
            candidates.clear();
            for (int y = top + 1; y < bottom - 1; ++y) {
                for (int x = left + 1; x < right - 1; ++x) {
                    for (const auto size : {SDL_FPoint{1, 1}, {2, 1}, {3, 1}, {1, 2}, {1, 3}}) {
                        if (x + size.x > right - 1 || y + size.y > bottom - 1) { continue; }
                        const SDL_FRect wall{bounds.x + x * tileSize, bounds.y + y * tileSize,
                            size.x * tileSize, size.y * tileSize};
                        const auto overlapsWall = [&](const SDL_FRect& reserved) {
                            return SDL_HasRectIntersectionFloat(&wall, &reserved);
                        };
                        if (std::none_of(reservedAreas.begin(), reservedAreas.end(), overlapsWall)) {
                            candidates.push_back(wall);
                        }
                    }
                }
            }
            if (candidates.empty()) { throw std::logic_error("Arena sector has no valid wall positions"); }
            // 直接用标准引擎的整数选取候选，使种子在不同标准库下也能复现。
            walls_.push_back(candidates[random() % candidates.size()]);
        }
    }
}

std::optional<std::uint32_t> parseSeed(std::string_view text) {
    if (text.empty()) { return std::nullopt; }
    std::uint32_t value;
    const auto end = text.data() + text.size();
    const auto result = std::from_chars(text.data(), end, value);
    if (result.ec == std::errc{} && result.ptr == end) { return value; }
    return std::nullopt;
}

bool Layout::canOccupy(SDL_FPoint center, SDL_FPoint size) const {
    const float halfWidth = size.x / 2;
    const float halfHeight = size.y / 2;
    if (center.x < bounds.x + halfWidth || center.x > bounds.x + bounds.w - halfWidth ||
        center.y < bounds.y + halfHeight || center.y > bounds.y + bounds.h - halfHeight) {
        return false;
    }
    return std::none_of(walls_.begin(), walls_.end(), [&](const SDL_FRect& wall) {
        return center.x > wall.x - halfWidth && center.x < wall.x + wall.w + halfWidth &&
            center.y > wall.y - halfHeight && center.y < wall.y + wall.h + halfHeight;
    });
}

bool Layout::hasLineOfSight(SDL_FPoint from, SDL_FPoint to) const {
    for (const auto& wall : walls_) {
        // SDL 会裁剪传入的线段，每面墙都要检查原始线段。
        auto start = from;
        auto end = to;
        if (SDL_GetRectAndLineIntersectionFloat(&wall, &start.x, &start.y, &end.x, &end.y)) { return false; }
    }
    return true;
}

SDL_FPoint Layout::move(SDL_FPoint center, SDL_FPoint size, SDL_FPoint displacement, SolidActors actors) const {
    center.x = moveAlongAxis(walls_, actors, center.x, center.y, size.x / 2, size.y / 2, displacement.x, true);
    center.y = moveAlongAxis(walls_, actors, center.y, center.x, size.y / 2, size.x / 2, displacement.y, false);
    return center;
}

} // namespace zombie::arena
