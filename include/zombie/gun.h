#pragma once

#include "zombie/weapon_model.h"
#include <cstdint>

namespace zombie {

class Player;
class ZombieGroup;
namespace arena { class Layout; }

struct GunAttributes {
    int magazineCapacity = 25;
    int startingAmmo = 100;
    int damage = 20;
    double shotInterval = 0.2; // 秒。
    double reloadDuration = 1; // 秒。
    float range = 400;        // 世界单位。
};

class Gun {
public:
    explicit Gun(const GunAttributes& attributes = {});

    // 推进冷却和换弹，返回本逻辑步是否实际开了一枪。
    bool update(double deltaTime, bool fireRequested, bool reloadPressed);
    int magazineAmmo() const { return magazineAmmo_; }
    std::int64_t reserveAmmo() const { return reserveAmmo_; }
    void addReserveAmmo(int rounds);
    bool reloading() const { return reloadRemaining_ > 0; }
    const GunAttributes& attributes() const { return attributes_; }
    const WeaponModel& model() const { return model_; }
    void setModel(const WeaponModel& model);

private:
    bool startReload();

    GunAttributes attributes_;
    WeaponModel model_;
    int magazineAmmo_ = 0;
    std::int64_t reserveAmmo_ = 0;
    double shotCooldown_ = 0;
    double reloadRemaining_ = 0;
};

enum class ShotImpact { none, wall, zombie };

struct ShotEffect {
    static constexpr double duration = 0.12;
    SDL_FPoint muzzle;
    SDL_FPoint end;
    ShotImpact impact = ShotImpact::none;
    double remaining = duration;
};

// 已经消耗弹药的射击立即结算，返回绘制所需的实际终点。
ShotEffect resolveShot(const Player& player, const arena::Layout& layout, ZombieGroup& zombies);

} // namespace zombie
