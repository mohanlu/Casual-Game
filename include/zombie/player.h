#pragma once
#include "zombie/entity.h"

namespace zombie {
// 玩家独立数值配置；修改默认值会应用于之后创建的玩家。
struct PlayerAttributes {
    int maxHealth = 100;
    float moveSpeed = 180; // 世界单位／秒。
};

// 玩家角色及其专属属性。
class Player : public Entity {
public:
    // 初始化玩家出生位置、移动速率及弹药。
    explicit Player(SDL_FPoint position = {320, 240}, const PlayerAttributes& attributes = {});
    // 玩家逻辑更新入口，deltaTime 单位为秒。
    void update(double deltaTime) override;
    // 根据玩家外观状态选择图片。
    SpriteId spriteId() const override;
    // 获取剩余弹药数量。
    int ammo() const { return ammo_; }

private:
    int ammo_ = 100; // 玩家剩余弹药。
};
} // namespace zombie
