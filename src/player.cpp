#include "zombie/player.h"
#include "zombie/entity_move.h"
#include <cmath>
#include <stdexcept>

namespace zombie {
Player::Player(SDL_FPoint position, const PlayerAttributes& attributes)
    : Entity(position, attributes.moveSpeed) {
    if (attributes.maxHealth <= 0 || !std::isfinite(attributes.moveSpeed) || attributes.moveSpeed < 0) {
        throw std::invalid_argument("Player health must be positive and speed must be finite and nonnegative");
    }
    maxHealth_ = attributes.maxHealth;
    health_ = maxHealth_;
    size_ = {64, 64}; // 玩家图像及碰撞框按原尺寸放大两倍。
}

void Player::update(double deltaTime) {
    EntityMove::update(*this, deltaTime);
}

void Player::setRelativeMoveDirection(SDL_FPoint input) {
    const double radians = angle_ * (3.14159265358979323846 / 180);
    const float forwardX = static_cast<float>(std::cos(radians));
    const float forwardY = static_cast<float>(std::sin(radians));
    setMoveDirection({-input.y * forwardX - input.x * forwardY,
        -input.y * forwardY + input.x * forwardX});
}

void Player::setWeaponModel(const WeaponModel& model) {
    const auto finitePoint = [](SDL_FPoint p) { return std::isfinite(p.x) && std::isfinite(p.y); };
    if (model.texturePath.empty() || !finitePoint(model.size) || model.size.x <= 0 || model.size.y <= 0 ||
        !finitePoint(model.grip) || !finitePoint(model.attachment) || !finitePoint(model.muzzle) ||
        !std::isfinite(model.source.x) || !std::isfinite(model.source.y) ||
        !std::isfinite(model.source.w) || !std::isfinite(model.source.h) ||
        model.source.x < 0 || model.source.y < 0 || model.source.w < 0 || model.source.h < 0 ||
        ((model.source.w == 0) != (model.source.h == 0))) {
        throw std::invalid_argument("Invalid weapon model");
    }
    weaponModel_ = model;
}

SDL_FPoint Player::weaponMuzzlePosition() const {
    return localToWorld({weaponModel_.attachment.x + weaponModel_.muzzle.x - weaponModel_.grip.x,
        weaponModel_.attachment.y + weaponModel_.muzzle.y - weaponModel_.grip.y});
}

void Player::aimAt(SDL_FPoint target) {
    const double dx = static_cast<double>(target.x) - position_.x;
    const double dy = static_cast<double>(target.y) - position_.y;
    if (dx == 0 && dy == 0) { return; }
    constexpr double radiansToDegrees = 180.0 / 3.14159265358979323846;
    angle_ = std::atan2(dy, dx) * radiansToDegrees;
}

SpriteId Player::spriteId() const {
    return actorSprite(ActorType::player, visualState_);
}
} // namespace zombie
