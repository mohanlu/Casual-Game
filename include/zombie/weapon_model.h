#pragma once
#include <SDL3/SDL.h>
#include <string>

namespace zombie {
// 武器外观接口，不包含伤害、弹药、射速等战斗规则。默认图片朝右。
struct WeaponModel {
    std::string texturePath = "images/player_parts.png";
    SDL_FRect source{99, 907, 439, 103}; // PNG 源选区；宽高均为 0 时使用整张图片。
    SDL_FPoint size{24, 6};             // 游戏中的显示宽高。
    SDL_FPoint grip{7, 3};              // 握把在显示矩形内的位置。
    SDL_FPoint attachment{8, 4};        // 从玩家中心沿瞄准方向及其右侧的握持点偏移。
    SDL_FPoint muzzle{24, 3};           // 枪口在显示矩形内的位置，预留给射击特效。
};
} // namespace zombie
