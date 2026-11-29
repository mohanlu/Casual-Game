#include "zombie/entity.h"

namespace zombie {

Entity::Entity(SDL_FPoint position, float moveSpeed)
    : position_(position), moveSpeed_(moveSpeed) {}

void Entity::takeDamage(int /*damage*/) {
    // TODO: 处理扣血、受伤反馈和死亡。
}

} // namespace zombie
