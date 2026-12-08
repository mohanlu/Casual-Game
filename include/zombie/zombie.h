#pragma once
#include "zombie/entity.h"
#include <cstdint>
#include <random>

namespace zombie {
class Player;
inline constexpr float zombieChaseDistance = 500; // 世界单位，按角色中心之间的距离计算。

struct ZombieAttributes {
    int maxHealth = 100;
    float moveSpeed = 90; // 世界单位／秒。
    float perceptionDistance = zombieChaseDistance;
    int contactDamage = 5;
};

// 僵尸种类，当前提供基础僵尸。
enum class ZombieType { basic };

// 僵尸角色及其专属属性。
class Zombie : public Entity {
public:
    static constexpr int bodySize = 24;
    // 初始化僵尸出生位置、种类和移动速率。
    explicit Zombie(SDL_FPoint position = {0, 0}, ZombieType type = ZombieType::basic,
        const ZombieAttributes& attributes = {}, std::uint32_t wanderSeed = 0);
    void update(double deltaTime, const arena::Layout& layout, arena::SolidActors actors = {}) override;
    void updateAgainst(Player& target, double deltaTime, const arena::Layout& layout);
    double facingAngle() const { return facingAngle_; }
    ActorType actorType() const override { return ActorType::zombie; }
    // 获取僵尸种类。
    ZombieType type() const { return type_; }

private:
    void setWanderVelocity(double deltaTime);

    ZombieType type_; // 当前僵尸的种类。
    float perceptionDistance_;
    int contactDamage_;
    double facingAngle_ = 0;
    std::minstd_rand wanderRandom_;
    double wanderWait_;
    double wanderTime_ = 0;
    SDL_FPoint wanderDirection_{};
};
} // namespace zombie
