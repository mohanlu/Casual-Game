#pragma once
#include "zombie/entity.h"

namespace zombie {
// 僵尸种类，当前提供基础僵尸。
enum class ZombieType { basic };

// 僵尸角色及其专属属性。
class Zombie : public Entity {
public:
    // 初始化僵尸出生位置、种类和移动速率。
    explicit Zombie(SDL_FPoint position = {0, 0}, ZombieType type = ZombieType::basic);
    // 僵尸逻辑更新入口，deltaTime 单位为秒。
    void update(double deltaTime) override;
    // 根据僵尸外观状态选择图片。
    SpriteId spriteId() const override;
    // 获取僵尸种类。
    ZombieType type() const { return type_; }

private:
    ZombieType type_; // 当前僵尸的种类。
};
} // namespace zombie
