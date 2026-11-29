#include "zombie/zombie.h"

namespace zombie {
Zombie::Zombie(SDL_FPoint position, ZombieType type) : Entity(position, 45), type_(type) {}

void Zombie::update(double /*deltaTime*/) {
    // TODO(D04): 接入僵尸追踪、碰撞和接触战斗。
}

SpriteId Zombie::spriteId() const {
    return actorSprite(ActorType::zombie, visualState_);
}
} // namespace zombie
