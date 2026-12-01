#include "zombie/entity.h"
#include "zombie/entity_move.h"
#include <cmath>

namespace zombie {

Entity::Entity(SDL_FPoint position, float moveSpeed)
    : position_(position), moveSpeed_(moveSpeed) {}

void Entity::setMoveDirection(SDL_FPoint direction) { EntityMove::setDirection(*this, direction); }

SDL_FPoint Entity::footOffset(bool left) const { return EntityMove::legPose(*this, left).foot; }

SDL_FPoint Entity::localToWorld(SDL_FPoint local) const {
    const double angle = angle_ * (3.14159265358979323846 / 180);
    return {position_.x + static_cast<float>(local.x * std::cos(angle) - local.y * std::sin(angle)),
        position_.y + static_cast<float>(local.x * std::sin(angle) + local.y * std::cos(angle))};
}

void Entity::takeDamage(int /*damage*/) {
    // TODO: 处理扣血、受伤反馈和死亡。
}

} // namespace zombie
