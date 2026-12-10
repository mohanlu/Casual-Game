#pragma once

#include "zombie/game_clock.h"
#include "zombie/arena.h"
#include "zombie/input.h"
#include "zombie/item.h"
#include "zombie/resources.h"
#include "zombie/graphics.h"
#include "zombie/menu.h"
#include "zombie/player.h"
#include "zombie/zombie_group.h"
#include "zombie/camera.h"
#include <optional>
#include <vector>

namespace zombie {

class Windows {
public:
    explicit Windows(std::optional<std::uint32_t> launchSeed = std::nullopt) : launchSeed_(launchSeed) {}
    ~Windows();
    Windows(const Windows&) = delete;
    Windows& operator=(const Windows&) = delete;
    // 窗口与界面流程的入口，返回程序退出码。
    int run();
    // 由主线程中的战斗逻辑调用；只允许 Playing -> Victory / Defeat。
    bool finishGame(bool won);
    GameState state() const { return flow_.state(); }

private:
    void initialize();
    void handleEvent(const SDL_Event& event);
    void handleMenuEvent(const SDL_Event& event); // 处理菜单按钮、返回及暂停恢复操作。
    bool handleSetupInput(const SDL_Event& event);
    void setSeedFocus(bool focused);
    void editSeed(std::string_view digits);
    void handleGameEvent(const SDL_Event& event); // 处理游戏快捷键及后续角色操作。
    void update(double deltaTime);
    void interactWithItems(SDL_FPoint mouse);
    SDL_FPoint mousePosition() const;
    void advanceClock(Uint64 now);
    void render();
    void updateViewport();
    void shutdown();
    // 菜单操作与状态切换后的输入／界面刷新。
    void applyAction(MenuAction action);
    void refreshState();
    void resetGameInput();
    void changeDisplay(bool fullscreen);

    std::unique_ptr<SDL_Window, SdlDeleter> window_;
    std::unique_ptr<SDL_Renderer, SdlDeleter> renderer_;
    std::unique_ptr<Resources> resources_;
    std::unique_ptr<GameGraphics> graphics_;
    std::unique_ptr<Menu> menu_;
    std::unique_ptr<Player> player_;
    ZombieGroup zombies_;
    ItemField itemField_;
    Inventory inventory_;
    std::vector<SDL_FRect> zombieBounds_;
    std::vector<ShotEffect> shots_;
    std::optional<std::uint32_t> launchSeed_;
    arena::Layout arena_;
    Camera camera_;
    GameFlow flow_;
    Settings settings_;
    std::filesystem::path settingsPath_;
    MenuPage page_ = MenuPage::Default;
    RoundSetup setup_;
    std::string menuStatus_;
    Input input_;
    GameClock clock_;
    bool sdlInitialized_ = false;
    bool ttfInitialized_ = false;
    bool running_ = false;
    bool focused_ = true;
    bool minimized_ = false;
    bool vsync_ = false;
    bool inventoryOpen_ = false;
    float viewWidth_ = 960, viewHeight_ = 720;
};

} // namespace zombie
