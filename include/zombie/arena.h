#pragma once

#include <SDL3/SDL_rect.h>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

namespace zombie::arena {

inline constexpr float tileSize = 64;
// 在生成区域四周留出空间，使靠近 x=0、y=0 的实体也能完整放入地图。
inline constexpr SDL_FRect bounds{-128, -128, 1280, 960};
inline constexpr SDL_FPoint playerSpawn{320, 240};
inline constexpr int zombieSpawnX = 740;
inline constexpr int zombieSpawnMinY = 0;
inline constexpr int zombieSpawnMaxY = 479;
inline constexpr SDL_FPoint initialZombieSpawn{zombieSpawnX, 320};
inline constexpr SDL_Rect ammoSpawnArea{0, 0, 640, 480}; // 右、下边缘不含在内。

class Layout {
public:
    Layout() = default;
    explicit Layout(std::uint32_t seed);
    const std::vector<SDL_FRect>& walls() const { return walls_; }

    // 以实体中心和完整尺寸检查生成位置，允许贴边，禁止重叠。
    bool canOccupy(SDL_FPoint center, SDL_FPoint size) const;
    bool hasLineOfSight(SDL_FPoint from, SDL_FPoint to) const;
    // 从可用位置出发逐轴扫掠，沿墙滑动，每个轴都停在最近的阻挡面。
    SDL_FPoint move(SDL_FPoint center, SDL_FPoint size, SDL_FPoint displacement) const;

private:
    std::vector<SDL_FRect> walls_;
};

std::optional<std::uint32_t> parseSeed(std::string_view text);

} // namespace zombie::arena
