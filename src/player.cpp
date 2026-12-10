#include "zombie/player.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace zombie {
namespace {
constexpr double pi = 3.14159265358979323846;
constexpr double knockbackDuration = 0.1;
}

Player::Player(SDL_FPoint position, const PlayerAttributes& attributes, const GunAttributes& gunAttributes)
    : Entity(position, attributes.moveSpeed, 32), gun_(gunAttributes), contactDamageInterval_(attributes.contactDamageInterval),
      contactKnockbackDistance_(attributes.contactKnockbackDistance) {
    if (attributes.maxHealth <= 0 || !std::isfinite(attributes.moveSpeed) || attributes.moveSpeed < 0 ||
        !std::isfinite(contactDamageInterval_) || contactDamageInterval_ <= 0 ||
        !std::isfinite(contactKnockbackDistance_) || contactKnockbackDistance_ < 0) {
        throw std::invalid_argument("Invalid player health, speed or contact attributes");
    }
    maxHealth_ = attributes.maxHealth;
    health_ = maxHealth_;
}

void Player::update(double deltaTime, const arena::Layout& layout, arena::SolidActors actors) {
    if (health() == 0) { return; }
    const auto inputVelocity = velocity_;
    if (knockbackRemaining_ > 0 && deltaTime > 0) {
        const double elapsed = std::min(deltaTime, knockbackRemaining_);
        const auto pushFraction = static_cast<float>(elapsed / deltaTime);
        const float inputFraction = 1 - pushFraction;
        // 击退期间短暂接管位移，防止按住朝向僵尸的方向直接抵消击退。
        setVelocity({knockbackVelocity_.x * pushFraction + inputVelocity.x * inputFraction,
            knockbackVelocity_.y * pushFraction + inputVelocity.y * inputFraction});
        knockbackRemaining_ = knockbackRemaining_ <= elapsed + 1e-12 ? 0 : knockbackRemaining_ - elapsed;
    }
    Entity::update(deltaTime, layout, actors);
    setVelocity(inputVelocity);
    // 固定步长累计到间隔边界时，忽略浮点舍入留下的微小余量。
    contactCooldown_ = contactCooldown_ <= deltaTime + 1e-12 ? 0 : contactCooldown_ - deltaTime;
}

bool Player::heal(int amount) {
    if (amount <= 0 || health_ <= 0 || health_ >= maxHealth_) { return false; }
    health_ += std::min(amount, maxHealth_ - health_);
    return true;
}

void Player::takeContactDamage(int damage, SDL_FPoint direction) {
    if (damage <= 0 || health() == 0 || contactCooldown_ > 0) { return; }
    takeDamage(damage);
    contactCooldown_ = contactDamageInterval_;
    if (health() == 0 || contactKnockbackDistance_ == 0) { return; }
    const float length = std::hypot(direction.x, direction.y);
    const auto speed = static_cast<float>(contactKnockbackDistance_ / knockbackDuration);
    knockbackVelocity_ = length > 0 ? SDL_FPoint{direction.x / length * speed, direction.y / length * speed}
        : SDL_FPoint{speed, 0};
    knockbackRemaining_ = knockbackDuration;
}

SDL_FPoint Player::localToWorld(SDL_FPoint local) const {
    const double radians = facingAngle_ * pi / 180;
    const double cosAngle = std::cos(radians);
    const double sinAngle = std::sin(radians);
    return {position_.x + static_cast<float>(local.x * cosAngle - local.y * sinAngle),
        position_.y + static_cast<float>(local.x * sinAngle + local.y * cosAngle)};
}

SDL_FPoint Player::weaponMuzzlePosition() const {
    const auto& model = weaponModel();
    return localToWorld({model.attachment.x + model.muzzle.x - model.grip.x,
        model.attachment.y + model.muzzle.y - model.grip.y});
}

void Player::aimAt(SDL_FPoint target) {
    if (health() == 0) { return; }
    const double dx = static_cast<double>(target.x) - position_.x;
    const double dy = static_cast<double>(target.y) - position_.y;
    if (dx == 0 && dy == 0) { return; }
    facingAngle_ = std::atan2(dy, dx) * 180 / pi;
}
} // namespace zombie
