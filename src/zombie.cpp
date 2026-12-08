#include "zombie/zombie.h"
#include "zombie/player.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>

namespace zombie {
namespace {
constexpr double wanderMinWait = 2.5;
constexpr float diagonal = 0.7071067812f;
constexpr std::array<SDL_FPoint, 8> wanderDirections{{
    {1, 0}, {diagonal, diagonal}, {0, 1}, {-diagonal, diagonal},
    {-1, 0}, {-diagonal, -diagonal}, {0, -1}, {diagonal, -diagonal},
}};
}

Zombie::Zombie(SDL_FPoint position, ZombieType type, const ZombieAttributes& attributes, std::uint32_t wanderSeed)
    : Entity(position, attributes.moveSpeed, bodySize), type_(type),
      perceptionDistance_(attributes.perceptionDistance), contactDamage_(attributes.contactDamage),
      wanderRandom_(wanderSeed), wanderWait_(wanderMinWait) {
    if (attributes.maxHealth <= 0 || !std::isfinite(moveSpeed_) || moveSpeed_ < 0 ||
        !std::isfinite(perceptionDistance_) || perceptionDistance_ < 0 || contactDamage_ <= 0) {
        throw std::invalid_argument("Invalid zombie health, speed, perception distance or contact damage");
    }
    health_ = maxHealth_ = attributes.maxHealth;
}

void Zombie::setWanderVelocity(double deltaTime) {
    if (wanderTime_ <= 0) {
        wanderWait_ -= deltaTime;
        if (wanderWait_ > 1e-12) {
            setVelocity({});
            return;
        }
        wanderDirection_ = wanderDirections[wanderRandom_() % wanderDirections.size()];
        wanderTime_ = 0.8 + (wanderRandom_() % 601) / 1000.0;
        wanderWait_ = wanderMinWait + (wanderRandom_() % 1501) / 1000.0;
    }
    const float speed = moveSpeed_ * 0.5f * static_cast<float>(std::min(1.0, wanderTime_ / deltaTime));
    setVelocity({wanderDirection_.x * speed, wanderDirection_.y * speed});
    wanderTime_ = std::max(0.0, wanderTime_ - deltaTime);
}

void Zombie::update(double deltaTime, const arena::Layout& layout, arena::SolidActors actors) {
    const auto before = position_;
    Entity::update(deltaTime, layout, actors);
    const SDL_FPoint moved{position_.x - before.x, position_.y - before.y};
    if (moved.x != 0 || moved.y != 0) {
        constexpr double radiansToDegrees = 57.29577951308232;
        facingAngle_ = std::atan2(static_cast<double>(moved.y), moved.x) * radiansToDegrees;
    } else if (wanderTime_ > 0) {
        wanderTime_ = 0; // 完全撞停后先等待，再选择新的游走方向。
    }
}

void Zombie::updateAgainst(Player& target, double deltaTime, const arena::Layout& layout) {
    if (health() == 0 || deltaTime <= 0) { return; }
    const auto targetCenter = target.position();
    const auto targetBounds = target.collisionBounds();
    const auto touchesTarget = [&] {
        const auto bounds = collisionBounds();
        constexpr float tolerance = 0.001f; // 贴边时的坐标舍入误差。
        return bounds.x <= targetBounds.x + targetBounds.w + tolerance &&
            targetBounds.x <= bounds.x + bounds.w + tolerance &&
            bounds.y <= targetBounds.y + targetBounds.h + tolerance &&
            targetBounds.y <= bounds.y + bounds.h + tolerance;
    };
    const SDL_FPoint direction{targetCenter.x - position_.x, targetCenter.y - position_.y};
    const bool inContact = touchesTarget();
    const bool canChase = target.health() > 0 && !inContact &&
        std::hypot(direction.x, direction.y) <= perceptionDistance_ && layout.hasLineOfSight(position_, targetCenter);
    if (canChase || inContact || target.health() == 0) {
        wanderTime_ = 0;
        wanderWait_ = wanderMinWait;
        setMoveDirection(canChase ? direction : SDL_FPoint{});
    } else {
        setWanderVelocity(deltaTime);
    }
    update(deltaTime, layout, {&targetBounds, 1});
    if (touchesTarget()) {
        setMoveDirection({});
        target.takeContactDamage(contactDamage_, {targetCenter.x - position_.x, targetCenter.y - position_.y});
    }
}

} // namespace zombie
