#include "zombie/entity_move.h"
#include <cmath>
#include <stdexcept>

namespace zombie {
namespace {
Sprite loadSprite(Resources& resources, const std::string& path, SDL_FRect source) {
    auto* texture = resources.texture(path);
    float width = 0, height = 0;
    if (!SDL_GetTextureSize(texture, &width, &height) ||
        !SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST)) { throw std::runtime_error(SDL_GetError()); }
    if (source.w == 0 && source.h == 0) { source = {0, 0, width, height}; }
    if (source.x + source.w > width || source.y + source.h > height) {
        throw std::runtime_error("Sprite source exceeds image: " + path);
    }
    return {texture, source};
}
}

EntityMove::EntityMove(Resources& resources, const EntityMoveModel& model)
    : body_(loadSprite(resources, model.texturePath, model.bodySource)),
      leg_(loadSprite(resources, model.texturePath, model.legSource)) {}

void EntityMove::update(Entity& entity, double deltaTime) {
    entity.position_.x += entity.velocity_.x * static_cast<float>(deltaTime);
    entity.position_.y += entity.velocity_.y * static_cast<float>(deltaTime);
    const double distance = std::hypot(entity.velocity_.x, entity.velocity_.y) * deltaTime;
    if (distance > 0) {
        entity.walkPhase_ = std::fmod(entity.walkPhase_ + distance * (2 * 3.14159265358979323846 / 64),
            2 * 3.14159265358979323846);
    } else { entity.walkPhase_ = 0; }
}

void EntityMove::setDirection(Entity& entity, SDL_FPoint direction) {
    const float length = std::hypot(direction.x, direction.y);
    entity.setVelocity(length > 0 ? SDL_FPoint{direction.x / length * entity.moveSpeed_,
        direction.y / length * entity.moveSpeed_} : SDL_FPoint{0, 0});
}

LegPose EntityMove::legPose(const Entity& entity, bool left) {
    // 髋部固定在躯干遮挡区内，脚位于身体前缘。仅脚落点改变，腿根不平移。
    const float side = left ? -1.0f : 1.0f;
    LegPose pose{{-9, side * 5.5f}, {14, side * 12}};
    const float speed = std::hypot(entity.velocity_.x, entity.velocity_.y);
    if (speed > 0) {
        const double angle = entity.angle_ * (3.14159265358979323846 / 180);
        const float stride = static_cast<float>(std::sin(entity.walkPhase_) * 5) * (left ? 1 : -1);
        pose.foot.x += stride * static_cast<float>(entity.velocity_.x * std::cos(angle) +
            entity.velocity_.y * std::sin(angle)) / speed;
        // 侧步幅度收小，避免瞄准与移动方向不同时双腿交叉或离体。
        pose.foot.y += stride * 0.45f * static_cast<float>(-entity.velocity_.x * std::sin(angle) +
            entity.velocity_.y * std::cos(angle)) / speed;
    }
    const auto size = entity.size();
    pose.hip.x *= size.x / 64; pose.hip.y *= size.y / 64;
    pose.foot.x *= size.x / 64; pose.foot.y *= size.y / 64;
    return pose;
}

void EntityMove::draw(SDL_Renderer* renderer, Resources& resources,
    const Entity& entity, const Camera& camera, const WeaponModel* weapon) const {
    auto drawPart = [&](const Sprite& sprite, SDL_FPoint localCenter, SDL_FPoint size) {
        const auto center = entity.localToWorld(localCenter);
        sprite.draw(renderer, camera.worldToScreen({center.x - size.x / 2, center.y - size.y / 2,
            size.x, size.y}), entity.angle());
    };
    const auto size = entity.size();
    // 裤腿与鞋分开：裤腿连接髋部和脚踝，鞋保持固定大小，避免整条腿伸缩成滑板。
    Sprite trouser = leg_, boot = leg_;
    trouser.source.w *= 0.70f;
    boot.source.x += leg_.source.w * 0.70f;
    boot.source.w *= 0.30f;
    for (bool left : {true, false}) {
        const auto pose = legPose(entity, left);
        const auto hip = entity.localToWorld(pose.hip);
        const auto foot = entity.localToWorld({pose.foot.x - 3 * size.x / 64, pose.foot.y});
        const float dx = foot.x - hip.x, dy = foot.y - hip.y;
        // 裤腿两端连接髋部和脚踝，躯干最后绘制覆盖根部接缝。
        const float length = std::hypot(dx, dy);
        const SDL_FRect bounds{(hip.x + foot.x) / 2 - length / 2,
            (hip.y + foot.y) / 2 - 3.5f * size.y / 64, length, 7 * size.y / 64};
        trouser.draw(renderer, camera.worldToScreen(bounds), std::atan2(dy, dx) * (180 / 3.14159265358979323846));
        drawPart(boot, pose.foot, {10 * size.x / 64, 7 * size.y / 64});
    }
    if (weapon) {
        const auto gun = loadSprite(resources, weapon->texturePath, weapon->source);
        drawPart(gun, {weapon->attachment.x + weapon->size.x / 2 - weapon->grip.x,
            weapon->attachment.y + weapon->size.y / 2 - weapon->grip.y}, weapon->size);
    }
    drawPart(body_, {-4 * size.x / 64, 0}, {36 * size.x / 64, 31.5f * size.y / 64});
}
} // namespace zombie
