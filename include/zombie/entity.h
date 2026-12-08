#pragma once

#include "zombie/arena.h"
#include "zombie/graphics.h"

namespace zombie {

// 角色公共数据；角色类型和专属属性由派生类负责。
class Entity {
public:
    // 支持通过 Entity 指针释放具体角色。
    virtual ~Entity() = default;

    // 推进角色逻辑，deltaTime 单位为秒。
    virtual void update(double deltaTime, const arena::Layout& layout, arena::SolidActors actors = {});
    virtual ActorType actorType() const = 0;
    SpriteId spriteId() const { return actorSprite(actorType(), visualState()); }
    void takeDamage(int damage);

    // 获取或设置角色中心的世界坐标。
    SDL_FPoint position() const { return position_; }
    void setPosition(SDL_FPoint position) { position_ = position; }
    // 获取角色的基础宽高。
    SDL_FPoint size() const { return {sideLength_, sideLength_}; }
    // 世界坐标中的轴对齐碰撞框，独立于图片朝向和枪械。
    SDL_FRect collisionBounds() const {
        return {position_.x - sideLength_ / 2, position_.y - sideLength_ / 2, sideLength_, sideLength_};
    }
    // 获取或设置速度向量，单位为世界单位／秒。
    SDL_FPoint velocity() const { return velocity_; }
    void setVelocity(SDL_FPoint velocity) { velocity_ = health_ > 0 ? velocity : SDL_FPoint{}; }
    // 玩家输入或僵尸 AI 均可提供方向，公共模块归一化后应用角色自身速率。
    void setMoveDirection(SDL_FPoint direction);
    // 获取角色的基础移动速率。
    float moveSpeed() const { return moveSpeed_; }
    // 获取当前生命值。
    int health() const { return health_; }
    // 获取生命值上限。
    int maxHealth() const { return maxHealth_; }
    // 获取正常、受伤或死亡外观状态。
    VisualState visualState() const;

protected:
    // 初始化出生位置和基础移动速率。
    Entity(SDL_FPoint position, float moveSpeed, float sideLength);
    SDL_FPoint position_{0, 0}; // 中心的世界坐标。
    float sideLength_;
    SDL_FPoint velocity_{0, 0}; // 世界单位／秒。
    float moveSpeed_ = 0;
    int maxHealth_ = 100;
    int health_ = 100;

private:
    double hurtTimeRemaining_ = 0;
};

} // namespace zombie
