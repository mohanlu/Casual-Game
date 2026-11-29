#include "zombie/player.h"

namespace zombie {
Player::Player(SDL_FPoint position) : Entity(position, 180) {}

void Player::update(double /*deltaTime*/) {
    // TODO(D03): 接入玩家移动、瞄准和碰撞。
}

SpriteId Player::spriteId() const {
    return actorSprite(ActorType::player, visualState_);
}
} // namespace zombie
