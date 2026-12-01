#include "zombie/zombie.h"
#include "zombie/entity_move.h"

namespace zombie {
Zombie::Zombie(SDL_FPoint position, ZombieType type) : Entity(position, 45), type_(type) {}

void Zombie::update(double deltaTime) {
    EntityMove::update(*this, deltaTime);
    // TODO(D04): AI 提供移动方向，接入追踪、碰撞和接触战斗。
}

SpriteId Zombie::spriteId() const {
    return actorSprite(ActorType::zombie, visualState_);
}
} // namespace zombie
