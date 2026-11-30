#include "zombie/player.h"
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

void Player::update(double /*deltaTime*/) {
    // TODO(D03): 接入玩家移动、瞄准和碰撞。
}

SpriteId Player::spriteId() const {
    return actorSprite(ActorType::player, visualState_);
}
} // namespace zombie
