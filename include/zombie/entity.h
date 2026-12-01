#pragma once

#include "zombie/graphics.h"

namespace zombie {

// 角色公共数据；角色类型和专属属性由派生类负责。
class Entity {
    friend class EntityMove;
public:
    // 支持通过 Entity 指针释放具体角色。
    virtual ~Entity() = default;

    // 推进角色逻辑，deltaTime 单位为秒。
    virtual void update(double deltaTime) = 0;
    // 获取角色当前外观对应的图片编号。
    virtual SpriteId spriteId() const = 0;
    void takeDamage(int damage);

    // 获取或设置角色中心的世界坐标。
    SDL_FPoint position() const { return position_; }
    void setPosition(SDL_FPoint position) { position_ = position; }
    // 获取角色的基础宽高。
    SDL_FPoint size() const { return size_; }
    // 世界坐标中的轴对齐碰撞框，以角色中心定位；朝向变化不旋转碰撞框。
    SDL_FRect collisionBounds() const {
        return {position_.x - size_.x / 2, position_.y - size_.y / 2, size_.x, size_.y};
    }
    // 获取或设置速度向量，单位为世界单位／秒。
    SDL_FPoint velocity() const { return velocity_; }
    void setVelocity(SDL_FPoint velocity) {
        velocity_ = velocity;
        if (velocity.x == 0 && velocity.y == 0) { walkPhase_ = 0; }
    }
    // 玩家输入或僵尸 AI 均可提供方向，公共模块归一化后应用角色自身速率。
    void setMoveDirection(SDL_FPoint direction);
    SDL_FPoint footOffset(bool left) const; // 局部脚落点，供动作检查和其他表现使用。
    SDL_FPoint localToWorld(SDL_FPoint local) const; // 随角色朝向旋转。
    // 获取或设置朝向角度，单位为度。
    double angle() const { return angle_; }
    void setAngle(double angle) { angle_ = angle; }
    // 获取角色的基础移动速率。
    float moveSpeed() const { return moveSpeed_; }
    // 获取当前生命值。
    int health() const { return health_; }
    // 获取生命值上限。
    int maxHealth() const { return maxHealth_; }
    // 获取正常、受伤或死亡外观状态。
    VisualState visualState() const { return visualState_; }

protected:
    // 初始化出生位置和基础移动速率。
    Entity(SDL_FPoint position, float moveSpeed);
    VisualState visualState_ = VisualState::normal;
    SDL_FPoint position_{0, 0}; // 中心的世界坐标。
    SDL_FPoint size_{32, 32};   // 绘制及轴对齐碰撞框尺寸。
    SDL_FPoint velocity_{0, 0}; // 世界单位／秒。
    double angle_ = 0;         // 朝右为 0 度，顺时针为正。
    float moveSpeed_ = 0;
    int maxHealth_ = 100;
    int health_ = 100;
    double walkPhase_ = 0; // 每个角色独立的步态相位，由 EntityMove 推进。

};

} // namespace zombie
