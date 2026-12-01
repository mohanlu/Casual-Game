#pragma once
#include <SDL3/SDL.h>

namespace zombie {

// 直接跟随目标的镜头；position 是可视区域左上角的世界坐标，不限制地图边界。
class Camera {
public:
    void follow(SDL_FPoint target, float viewWidth, float viewHeight) {
        position_ = {target.x - viewWidth / 2, target.y - viewHeight / 2};
    }

    SDL_FPoint position() const { return position_; }
    // screen 必须已经过窗口缩放换算，使用与绘制相同的逻辑坐标。
    SDL_FPoint screenToWorld(SDL_FPoint screen) const {
        return {screen.x + position_.x, screen.y + position_.y};
    }

    // 仅转换绘制位置，保留物体的世界坐标和尺寸。
    SDL_FRect worldToScreen(SDL_FRect bounds) const {
        bounds.x -= position_.x;
        bounds.y -= position_.y;
        return bounds;
    }

private:
    SDL_FPoint position_{0, 0};
};

} // namespace zombie
