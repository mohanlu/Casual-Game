#include "zombie/gun.h"
#include "zombie/player.h"
#include "zombie/zombie_group.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace zombie {
namespace {

double advanceTimer(double remaining, double deltaTime) {
    return remaining <= deltaTime + 1e-12 ? 0 : remaining - deltaTime;
}

} // namespace

Gun::Gun(const GunAttributes& attributes) : attributes_(attributes) {
    if (attributes_.magazineCapacity <= 0 || attributes_.startingAmmo < 0 || attributes_.damage <= 0 ||
        !std::isfinite(attributes_.shotInterval) || attributes_.shotInterval <= 0 ||
        !std::isfinite(attributes_.reloadDuration) || attributes_.reloadDuration <= 0 ||
        !std::isfinite(attributes_.range) || attributes_.range <= 0) {
        throw std::invalid_argument("Invalid gun attributes");
    }
    magazineAmmo_ = std::min(attributes_.magazineCapacity, attributes_.startingAmmo);
    reserveAmmo_ = attributes_.startingAmmo - magazineAmmo_;
}

bool Gun::startReload() {
    if (reloading() || magazineAmmo_ == attributes_.magazineCapacity || reserveAmmo_ == 0) { return false; }
    reloadRemaining_ = attributes_.reloadDuration;
    return true;
}

void Gun::addReserveAmmo(int rounds) {
    if (rounds > 0) {
        reserveAmmo_ += rounds;
        if (magazineAmmo_ == 0) { startReload(); }
    }
}

bool Gun::update(double deltaTime, bool fireRequested, bool reloadPressed) {
    shotCooldown_ = advanceTimer(shotCooldown_, deltaTime);
    if (reloading()) {
        reloadRemaining_ = advanceTimer(reloadRemaining_, deltaTime);
        if (reloading()) { return false; }
        const auto rounds = static_cast<int>(std::min<std::int64_t>(
            attributes_.magazineCapacity - magazineAmmo_, reserveAmmo_));
        magazineAmmo_ += rounds;
        reserveAmmo_ -= rounds;
    }
    if (reloadPressed && startReload()) { return false; }
    if (!fireRequested || shotCooldown_ > 0 || magazineAmmo_ == 0) { return false; }
    --magazineAmmo_;
    shotCooldown_ = attributes_.shotInterval;
    if (magazineAmmo_ == 0) { startReload(); }
    return true;
}

void Gun::setModel(const WeaponModel& model) {
    const auto finitePoint = [](SDL_FPoint p) { return std::isfinite(p.x) && std::isfinite(p.y); };
    if (model.texturePath.empty() || !finitePoint(model.size) || model.size.x <= 0 || model.size.y <= 0 ||
        !finitePoint(model.grip) || !finitePoint(model.attachment) || !finitePoint(model.muzzle) ||
        !std::isfinite(model.source.x) || !std::isfinite(model.source.y) || !std::isfinite(model.source.w) ||
        !std::isfinite(model.source.h) || model.source.x < 0 || model.source.y < 0 ||
        model.source.w < 0 || model.source.h < 0 || ((model.source.w == 0) != (model.source.h == 0))) {
        throw std::invalid_argument("Invalid weapon model");
    }
    model_ = model;
}

ShotEffect resolveShot(const Player& player, const arena::Layout& layout, ZombieGroup& zombies) {
    const auto& gun = player.gun();
    const auto& model = gun.model();
    constexpr double degreesToRadians = 3.14159265358979323846 / 180;
    const double angle = player.facingAngle() * degreesToRadians;
    const SDL_FPoint direction{static_cast<float>(std::cos(angle)), static_cast<float>(std::sin(angle))};
    const SDL_FPoint muzzle = player.weaponMuzzlePosition();
    // 从枪管后方一起检查，枪口伸进墙或敌人的边缘时也会命中近处。
    const auto origin = player.localToWorld({std::min(0.0f, model.attachment.x + model.muzzle.x - model.grip.x),
        model.attachment.y + model.muzzle.y - model.grip.y});
    const SDL_FPoint end{muzzle.x + direction.x * gun.attributes().range, muzzle.y + direction.y * gun.attributes().range};
    ShotEffect shot{muzzle, end};
    auto distanceAlongRay = [&](SDL_FPoint point) {
        return (point.x - origin.x) * direction.x + (point.y - origin.y) * direction.y;
    };
    float nearest = distanceAlongRay(end);
    std::size_t enemyIndex = 0;
    auto checkHit = [&](const SDL_FRect& bounds, ShotImpact impact) {
        auto entry = origin;
        auto exit = end;
        if (!SDL_GetRectAndLineIntersectionFloat(&bounds, &entry.x, &entry.y, &exit.x, &exit.y)) { return false; }
        const float distance = distanceAlongRay(entry);
        // 先检查墙，距离相等时保留墙体命中。
        if (shot.impact != ShotImpact::none && distance >= nearest) { return false; }
        nearest = distance;
        shot.end = entry;
        shot.impact = impact;
        return true;
    };
    for (const auto& wall : layout.walls()) { checkHit(wall, ShotImpact::wall); }
    for (std::size_t i = 0; i < zombies.members().size(); ++i) {
        const auto& enemy = zombies.members()[i];
        if (enemy.health() > 0 && checkHit(enemy.collisionBounds(), ShotImpact::zombie)) { enemyIndex = i; }
    }
    if (shot.impact == ShotImpact::zombie) { zombies.member(enemyIndex).takeDamage(gun.attributes().damage); }
    if (shot.impact != ShotImpact::none && nearest < distanceAlongRay(muzzle)) { shot.muzzle = shot.end; }
    return shot;
}

} // namespace zombie
