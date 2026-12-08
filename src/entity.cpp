#include "zombie/entity.h"
#include "zombie/arena.h"
#include <algorithm>
#include <cmath>

namespace zombie {

Entity::Entity(SDL_FPoint position, float moveSpeed, float sideLength)
    : position_(position), sideLength_(sideLength), moveSpeed_(moveSpeed) {}

void Entity::setMoveDirection(SDL_FPoint direction) {
    const float length = std::hypot(direction.x, direction.y);
    setVelocity(length > 0 ? SDL_FPoint{direction.x / length * moveSpeed_, direction.y / length * moveSpeed_}
        : SDL_FPoint{});
}

void Entity::update(double deltaTime, const arena::Layout& layout, arena::SolidActors actors) {
    if (health_ == 0) { return; }
    hurtTimeRemaining_ = std::max(0.0, hurtTimeRemaining_ - deltaTime);
    const auto seconds = static_cast<float>(deltaTime);
    position_ = layout.move(position_, size(), {velocity_.x * seconds, velocity_.y * seconds}, actors);
}

void Entity::takeDamage(int damage) {
    if (damage <= 0 || health_ == 0) { return; }
    health_ = std::max(0, health_ - damage);
    if (health_ == 0) {
        velocity_ = {};
    } else {
        hurtTimeRemaining_ = 0.18;
    }
}

VisualState Entity::visualState() const {
    if (health_ == 0) { return VisualState::dead; }
    return hurtTimeRemaining_ > 0 ? VisualState::hurt : VisualState::normal;
}

} // namespace zombie
