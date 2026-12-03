#include "zombie/zombie.h"

namespace zombie {
Zombie::Zombie(SDL_FPoint position, ZombieType type) : Entity(position, 45, 24), type_(type) {}

} // namespace zombie
