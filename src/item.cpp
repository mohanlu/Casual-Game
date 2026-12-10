#include "zombie/item.h"
#include "zombie/arena.h"
#include "zombie/player.h"
#include <algorithm>

namespace zombie {
namespace {

std::optional<float> nearbyDistanceSquared(const WorldItem& item, const arena::Layout& layout, const Player& player) {
    const auto center = player.position();
    const float dx = item.position.x - center.x, dy = item.position.y - center.y;
    const float distanceSquared = dx * dx + dy * dy;
    if (player.health() == 0 || distanceSquared > itemRules::nearbyRadius * itemRules::nearbyRadius ||
        !layout.hasLineOfSight(center, item.position)) { return std::nullopt; }
    return distanceSquared;
}

} // namespace

const char* itemName(ItemType type) {
    constexpr std::array<const char*, static_cast<std::size_t>(ItemType::count)> names{"弹药", "医疗包"};
    return names.at(static_cast<std::size_t>(type));
}

SDL_FRect WorldItem::bounds() const {
    const auto [width, height] = itemRules::worldSize;
    return {position.x - width / 2, position.y - height / 2, width, height};
}

bool Inventory::add(ItemType type) {
    if (type == ItemType::ammo || type >= ItemType::count) { return false; }
    const auto slot = std::find(slots_.begin(), slots_.end(), std::nullopt);
    if (slot == slots_.end()) { return false; }
    *slot = type;
    return true;
}

std::size_t Inventory::size() const {
    return static_cast<std::size_t>(std::count_if(slots_.begin(), slots_.end(),
        [](const auto& slot) { return slot.has_value(); }));
}

bool Inventory::use(std::size_t index, Player& player) {
    if (index >= slots_.size() || slots_[index] != ItemType::health ||
        !player.heal(itemRules::healthRecovery)) { return false; }
    slots_[index].reset();
    return true;
}

ItemField::ItemField(std::uint32_t seed, const arena::Layout& layout, const Player& player) : random_(seed) {
    for (const auto position : itemRules::healthSpawnPositions) {
        spawn(ItemType::health, layout, player, position);
    }
}

void ItemField::step(const arena::Layout& layout, const Player& player) {
    if (++ammoSteps_ < itemRules::ammoSpawnSteps) { return; }
    ammoSteps_ = 0;
    const auto count = std::count_if(items_.begin(), items_.end(), [](const WorldItem& item) {
        return item.type == ItemType::ammo;
    });
    if (static_cast<std::size_t>(count) < itemRules::ammoMapLimit) { spawn(ItemType::ammo, layout, player); }
}

bool ItemField::spawn(ItemType type, const arena::Layout& layout, const Player& player,
    std::optional<SDL_FPoint> preferred) {
    const auto playerBounds = player.collisionBounds();
    auto tryPosition = [&](SDL_FPoint position) {
        const WorldItem candidate{type, position};
        const auto bounds = candidate.bounds();
        if (!layout.canOccupy(position, itemRules::worldSize) ||
            SDL_HasRectIntersectionFloat(&bounds, &playerBounds)) { return false; }
        for (const auto& item : items_) {
            const auto occupied = item.bounds();
            if (SDL_HasRectIntersectionFloat(&bounds, &occupied)) { return false; }
        }
        items_.push_back(candidate);
        return true;
    };
    if (preferred && tryPosition(*preferred)) { return true; }

    const auto& map = arena::bounds;
    const auto [width, height] = itemRules::worldSize;
    const float left = map.x + width / 2, right = map.x + map.w - width / 2;
    const float top = map.y + height / 2, bottom = map.y + map.h - height / 2;
    std::uniform_real_distribution<float> x(left, right), y(top, bottom);
    for (int attempt = 0; attempt < 64; ++attempt) {
        if (tryPosition({x(random_), y(random_)})) { return true; }
    }
    // 拒绝采样连续失败时，检查每个地块的中心。
    for (float cy = map.y + arena::tileSize / 2; cy <= bottom; cy += arena::tileSize) {
        for (float cx = map.x + arena::tileSize / 2; cx <= right; cx += arena::tileSize) {
            if (tryPosition({cx, cy})) { return true; }
        }
    }
    return false;
}

std::vector<NearbyItem> ItemField::nearby(const arena::Layout& layout, const Player& player) const {
    std::vector<NearbyItem> nearby;
    for (std::size_t i = 0; i < items_.size(); ++i) {
        if (const auto distanceSquared = nearbyDistanceSquared(items_[i], layout, player)) {
            nearby.push_back({i, *distanceSquared});
        }
    }
    std::stable_sort(nearby.begin(), nearby.end(), [](const NearbyItem& a, const NearbyItem& b) {
        return a.distanceSquared < b.distanceSquared;
    });
    return nearby;
}

bool ItemField::pickUp(std::size_t index, const arena::Layout& layout, Player& player, Inventory& inventory) {
    if (index >= items_.size() || !nearbyDistanceSquared(items_[index], layout, player)) { return false; }
    const auto type = items_[index].type;
    if (type == ItemType::ammo) {
        player.gun().addReserveAmmo(player.gun().attributes().magazineCapacity);
    } else if (!inventory.add(type)) {
        return false;
    }
    items_.erase(items_.begin() + static_cast<std::ptrdiff_t>(index));
    return true;
}

} // namespace zombie
