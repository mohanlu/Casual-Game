#pragma once
#include "zombie/entity.h"
#include "zombie/weapon_model.h"
#include "zombie/camera.h"

namespace zombie {
struct LegPose {
    SDL_FPoint hip;
    SDL_FPoint foot;
};

// 不同角色可传入各自的分层图片，步态和连接方式共用。
struct EntityMoveModel {
    std::string texturePath = "images/player_parts.png";
    SDL_FRect bodySource{166, 172, 346, 303};
    SDL_FRect legSource{770, 273, 345, 114};
};

// 公共移动、步态与分层绘制；不依赖 Player，也不负责输入或 AI。
class EntityMove {
public:
    explicit EntityMove(Resources& resources, const EntityMoveModel& model = {});
    static void update(Entity& entity, double deltaTime);
    static void setDirection(Entity& entity, SDL_FPoint direction);
    static LegPose legPose(const Entity& entity, bool left);
    // 无武器角色（例如僵尸）省略 weapon；尺寸以 Entity::size 为基准缩放。
    void draw(SDL_Renderer* renderer, Resources& resources, const Entity& entity, const Camera& camera,
        const WeaponModel* weapon = nullptr) const;
private:
    Sprite body_;
    Sprite leg_;
};
} // namespace zombie
