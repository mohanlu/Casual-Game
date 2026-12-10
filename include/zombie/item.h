#pragma once

#include <SDL3/SDL_rect.h>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>
#include <vector>

namespace zombie {

class Player;
namespace arena { class Layout; }

enum class ItemType { ammo, health, count };

namespace itemRules {
inline constexpr int ammoSpawnSteps = 501;
inline constexpr std::size_t ammoMapLimit = 5;
inline constexpr int healthRecovery = 25;
inline constexpr SDL_FPoint worldSize{24, 24};
inline constexpr float nearbyRadius = 80;
// 数组长度决定开局医疗包数量。位置被占用时改用全图随机点。
inline constexpr std::array<SDL_FPoint, 3> healthSpawnPositions{{{160, 112}, {464, 420}, {344, 570}}};
}

const char* itemName(ItemType type);

struct WorldItem {
    ItemType type;
    SDL_FPoint position;
    SDL_FRect bounds() const;
};

struct NearbyItem {
    std::size_t index;
    float distanceSquared;
};

class Inventory {
public:
    static constexpr std::size_t capacity = 20;
    const auto& slots() const { return slots_; }
    std::size_t size() const;
    bool add(ItemType type);
    bool use(std::size_t index, Player& player);

private:
    std::array<std::optional<ItemType>, capacity> slots_{};
};

class ItemField {
public:
    ItemField() = default;
    ItemField(std::uint32_t seed, const arena::Layout& layout, const Player& player);
    void step(const arena::Layout& layout, const Player& player);
    const std::vector<WorldItem>& items() const { return items_; }
    std::vector<NearbyItem> nearby(const arena::Layout& layout, const Player& player) const;
    bool pickUp(std::size_t index, const arena::Layout& layout, Player& player, Inventory& inventory);

private:
    bool spawn(ItemType type, const arena::Layout& layout, const Player& player,
        std::optional<SDL_FPoint> preferred = std::nullopt);

    std::vector<WorldItem> items_;
    std::mt19937 random_;
    int ammoSteps_ = 0;
};

} // namespace zombie
