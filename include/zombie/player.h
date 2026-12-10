#pragma once
#include "zombie/arena.h"
#include "zombie/entity.h"
#include "zombie/gun.h"

namespace zombie {
// 玩家独立数值配置；修改默认值会应用于之后创建的玩家。
struct PlayerAttributes {
    int maxHealth = 100;
    float moveSpeed = 180; // 世界单位／秒。
    double contactDamageInterval = 0.5; // 秒。
    float contactKnockbackDistance = 12; // 世界单位。
};

// 玩家角色及其专属属性。
class Player : public Entity {
public:
    // 初始化玩家出生位置、移动速率及弹药。
    explicit Player(SDL_FPoint position = arena::playerSpawn, const PlayerAttributes& attributes = {},
        const GunAttributes& gunAttributes = {});
    void update(double deltaTime, const arena::Layout& layout, arena::SolidActors actors = {}) override;
    void takeContactDamage(int damage, SDL_FPoint direction);
    bool heal(int amount);
    // 人物朝向世界坐标目标；目标与中心重合时保留原朝向。
    void aimAt(SDL_FPoint target);
    ActorType actorType() const override { return ActorType::player; }
    // 获取剩余弹药数量。
    std::int64_t ammo() const { return gun_.magazineAmmo() + gun_.reserveAmmo(); }
    Gun& gun() { return gun_; }
    const Gun& gun() const { return gun_; }
    const WeaponModel& weaponModel() const { return gun_.model(); }
    void setWeaponModel(const WeaponModel& model) { gun_.setModel(model); }
    double facingAngle() const { return facingAngle_; } // 朝右为 0 度，顺时针为正。
    SDL_FPoint localToWorld(SDL_FPoint local) const;
    SDL_FPoint weaponMuzzlePosition() const;

private:
    Gun gun_;
    double facingAngle_ = 0;
    double contactDamageInterval_;
    double contactCooldown_ = 0;
    float contactKnockbackDistance_;
    SDL_FPoint knockbackVelocity_{};
    double knockbackRemaining_ = 0;
};
} // namespace zombie
