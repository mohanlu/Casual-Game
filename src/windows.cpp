#include "zombie/windows.h"
#include "zombie/viewport.h"
#include <algorithm>
#include <stdexcept>

namespace zombie {

namespace {
void require(bool success, const char* action) {
    if (!success) { throw std::runtime_error(std::string(action) + ": " + SDL_GetError()); }
}
}

Windows::~Windows() { shutdown(); }

void Windows::initialize() {
    sdlInitialized_ = true;
    require(SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS), "SDL_Init");
    require(TTF_Init(), "TTF_Init");
    ttfInitialized_ = true;
    settings_ = {};
    page_ = MenuPage::Default;
    setup_ = {};
    if (launchSeed_) { setup_.seedText = std::to_string(*launchSeed_); }
    menuStatus_.clear();
    char* preferences = SDL_GetPrefPath("ZombieGame", "ZombieGame");
    settingsPath_ = preferences ? std::filesystem::u8path(preferences) / "settings.ini" : std::filesystem::path{};
    SDL_free(preferences);
    if (!settingsPath_.empty()) { settings_.loadDisplay(settingsPath_); }
    window_.reset(SDL_CreateWindow("Zombie Game", 960, 720,
        SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY));
    require(window_ != nullptr, "SDL_CreateWindow");
    if (settings_.fullscreen && (!SDL_SetWindowFullscreen(window_.get(), true) ||
        !SDL_SyncWindow(window_.get()) || !(SDL_GetWindowFlags(window_.get()) & SDL_WINDOW_FULLSCREEN))) {
        SDL_SetWindowFullscreen(window_.get(), false);
        settings_.fullscreen = false;
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "Fullscreen unavailable: %s", SDL_GetError());
    }
    renderer_.reset(SDL_CreateRenderer(window_.get(), nullptr));
    require(renderer_ != nullptr, "SDL_CreateRenderer");
    vsync_ = SDL_SetRenderVSync(renderer_.get(), 1);
    updateViewport();
    require(SDL_SetRenderDrawBlendMode(renderer_.get(), SDL_BLENDMODE_BLEND), "UI blending");
    resources_ = std::make_unique<Resources>(renderer_.get());
    graphics_ = std::make_unique<GameGraphics>();
    graphics_->load(*resources_);
    flow_ = GameFlow{};
    menu_ = std::make_unique<Menu>();
    refreshState();
    focused_ = (SDL_GetWindowFlags(window_.get()) & SDL_WINDOW_INPUT_FOCUS) != 0;
    minimized_ = false;
    input_ = {};
    clock_.reset(SDL_GetTicksNS());
    running_ = true;
}

int Windows::run() {
    try {
        initialize();
        while (running_) {
            const auto frameStart = SDL_GetTicksNS();
            SDL_Event event;
            while (SDL_PollEvent(&event)) {
                // 先结算事件发生前的运行时间，再切换暂停／恢复状态。
                const auto now = SDL_GetTicksNS();
                advanceClock(event.common.timestamp == 0 ? now : std::min(now, event.common.timestamp));
                updateViewport();
                require(SDL_ConvertEventToRenderCoordinates(renderer_.get(), &event), "Input coordinates");
                handleEvent(event);
                clock_.setRunning(running_ && focused_ && !minimized_ && flow_.state() == GameState::Playing);
                if (!running_) { break; }
            }
            if (!running_) { break; }
            advanceClock(SDL_GetTicksNS());
            if (!minimized_) { render(); }
            // 无垂直同步或后台状态时主动限速。
            const Uint64 budget = (!focused_ || minimized_) ? 50'000'000 : 16'666'667;
            const auto spent = SDL_GetTicksNS() - frameStart;
            if ((!vsync_ || !focused_ || minimized_) && spent < budget) {
                SDL_DelayNS(budget - spent);
            }
        }
        shutdown();
        return 0;
    } catch (const std::exception& error) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "%s", error.what());
        shutdown();
        return 1;
    }
}

void Windows::handleEvent(const SDL_Event& event) {
    switch (event.type) {
    case SDL_EVENT_QUIT:
    case SDL_EVENT_WINDOW_CLOSE_REQUESTED: running_ = false; break;
    case SDL_EVENT_WINDOW_FOCUS_LOST: focused_ = false; resetGameInput(); break;
    case SDL_EVENT_WINDOW_FOCUS_GAINED: focused_ = true; break;
    case SDL_EVENT_WINDOW_MINIMIZED: minimized_ = true; resetGameInput(); break;
    case SDL_EVENT_WINDOW_RESTORED: minimized_ = false; break;
    default: break;
    }
    if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST) { menu_->handleEvent(event); }
    if ((!focused_ || minimized_) && setup_.seedFocused) {
        setSeedFocus(false);
        refreshState();
    }
    if (!running_ || !focused_ || minimized_) { return; }
    if (flow_.state() != GameState::Playing) {
        handleMenuEvent(event);
        return; // 消费菜单事件，阻止传入游戏分支。
    }
    handleGameEvent(event);
}

void Windows::handleMenuEvent(const SDL_Event& event) {
    if (page_ != MenuPage::Default) {
        if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat && event.key.scancode == SDL_SCANCODE_ESCAPE) {
            applyAction(MenuAction::Back);
        } else if (page_ != MenuPage::Setup || !handleSetupInput(event)) {
            applyAction(menu_->handleEvent(event));
        }
        return;
    }
    if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat && flow_.state() == GameState::Paused &&
        (event.key.scancode == SDL_SCANCODE_ESCAPE || event.key.scancode == SDL_SCANCODE_SPACE || event.key.scancode == SDL_SCANCODE_P)) {
        flow_.resume();
        refreshState();
        return;
    }
    applyAction(menu_->handleEvent(event));
}

void Windows::setSeedFocus(bool focused) {
    if (setup_.seedFocused == focused) { return; }
    require(focused ? SDL_StartTextInput(window_.get()) : SDL_StopTextInput(window_.get()), "Seed text input");
    setup_.seedFocused = focused;
    setup_.seedSelected = false;
}

void Windows::editSeed(std::string_view digits) {
    auto seed = setup_.seedSelected ? std::string{} : setup_.seedText;
    if (digits.size() <= 10 - seed.size() && digits.find_first_not_of("0123456789") == std::string_view::npos) {
        seed.append(digits);
        setup_.seedText = std::move(seed);
        setup_.seedSelected = false;
        menuStatus_.clear();
    } else {
        menuStatus_ = "请输入 0 到 4294967295 的整数";
    }
    refreshState();
}

bool Windows::handleSetupInput(const SDL_Event& event) {
    if (event.type == SDL_EVENT_TEXT_INPUT && setup_.seedFocused) {
        editSeed(event.text.text);
        return true;
    }
    if (event.type != SDL_EVENT_KEY_DOWN) { return false; }
    const auto key = event.key.scancode;
    if (!event.key.repeat && (key == SDL_SCANCODE_RETURN || key == SDL_SCANCODE_KP_ENTER)) {
        applyAction(MenuAction::Start);
        return true;
    }
    if (!setup_.seedFocused) { return false; }
    if ((event.key.mod & SDL_KMOD_CTRL) && key == SDL_SCANCODE_A) {
        setup_.seedSelected = !setup_.seedText.empty();
    } else if ((event.key.mod & SDL_KMOD_CTRL) && key == SDL_SCANCODE_V && !event.key.repeat) {
        char* digits = SDL_GetClipboardText();
        if (digits) {
            const std::string text(digits);
            SDL_free(digits);
            if (!text.empty()) { editSeed(text); }
        }
        return true;
    } else if (key == SDL_SCANCODE_BACKSPACE || key == SDL_SCANCODE_DELETE) {
        if (setup_.seedSelected) { setup_.seedText.clear(); }
        else if (!setup_.seedText.empty() && key == SDL_SCANCODE_BACKSPACE) { setup_.seedText.pop_back(); }
        setup_.seedSelected = false;
        menuStatus_.clear();
    } else {
        return false;
    }
    refreshState();
    return true;
}

void Windows::handleGameEvent(const SDL_Event& event) {
    if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat) {
        const auto key = event.key.scancode;
        if (key == SDL_SCANCODE_ESCAPE || key == SDL_SCANCODE_SPACE || key == SDL_SCANCODE_P) {
            flow_.pause();
            refreshState();
            return;
        }
        if (key == SDL_SCANCODE_V) {
            finishGame(true);
            return;
        }
    }
    input_.handleEvent(event);
}

void Windows::advanceClock(Uint64 now) {
    clock_.advanceTo(now, [this](double dt) {
        update(dt);
        input_.finishStep();
    });
    clock_.setRunning(running_ && focused_ && !minimized_ && flow_.state() == GameState::Playing);
}

void Windows::update(double deltaTime) {
    if (flow_.state() != GameState::Playing || !player_) { return; }
    flow_.update(deltaTime);
    player_->setMoveDirection(input_.movementDirection());
    zombies_.collectCollisionBounds(zombieBounds_);
    player_->update(deltaTime, arena_, {zombieBounds_.data(), zombieBounds_.size()});

    // 用移动后的镜头换算人物朝向。
    updateViewport();
    camera_.follow(player_->position(), viewWidth_, viewHeight_);
    const auto mouse = mousePosition();
    player_->aimAt(camera_.screenToWorld(mouse));

    for (auto& shot : shots_) { shot.remaining -= deltaTime; }
    shots_.erase(std::remove_if(shots_.begin(), shots_.end(), [](const ShotEffect& shot) {
        return shot.remaining <= 0;
    }), shots_.end());
    const auto& trigger = input_.mouseButton(SDL_BUTTON_LEFT);
    if (player_->gun().update(deltaTime, trigger.pressed || trigger.held, input_.key(SDL_SCANCODE_R).pressed)) {
        shots_.push_back(resolveShot(*player_, arena_, zombies_));
    }
    zombies_.update(*player_, deltaTime, arena_);
    if (player_->health() == 0) {
        finishGame(false);
        return;
    }
    itemField_.step(arena_, *player_);
    if (input_.key(SDL_SCANCODE_E).pressed) { inventoryOpen_ = !inventoryOpen_; }
    if (input_.key(SDL_SCANCODE_F).pressed) { interactWithItems(mouse); }
}

void Windows::interactWithItems(SDL_FPoint mouse) {
    const SDL_FPoint view{viewWidth_, viewHeight_};
    if (inventoryOpen_) {
        if (const auto slot = GameGraphics::inventorySlotAt(view, mouse)) {
            inventory_.use(*slot, *player_);
            return;
        }
    }
    const auto nearby = itemField_.nearby(arena_, *player_);
    if (const auto row = GameGraphics::nearbyRowAt(view, mouse, nearby.size())) {
        itemField_.pickUp(nearby[*row].index, arena_, *player_, inventory_);
        return;
    }
    for (const auto& entry : nearby) {
        if (itemField_.pickUp(entry.index, arena_, *player_, inventory_)) { return; }
    }
}

SDL_FPoint Windows::mousePosition() const {
    float windowX = 0, windowY = 0;
    SDL_GetMouseState(&windowX, &windowY);
    SDL_FPoint mouse;
    require(SDL_RenderCoordinatesFromWindow(renderer_.get(), windowX, windowY, &mouse.x, &mouse.y),
        "Game mouse coordinates");
    return mouse;
}

void Windows::updateViewport() {
    const auto size = fitViewport(renderer_.get());
    viewWidth_ = size.width; viewHeight_ = size.height;
    if (menu_) { menu_->setSize(viewWidth_, viewHeight_); }
}

void Windows::render() {
    updateViewport();
    require(SDL_SetRenderDrawColor(renderer_.get(), 24, 28, 34, 255), "Draw color");
    require(SDL_RenderClear(renderer_.get()), "Render clear");
    if (flow_.state() == GameState::Playing) {
        // 每帧使用最新玩家位置及可视尺寸，窗口缩放后仍保持玩家居中。
        if (player_) { camera_.follow(player_->position(), viewWidth_, viewHeight_); }
        graphics_->drawArena(renderer_.get(), camera_, {viewWidth_, viewHeight_}, arena_);
        for (const auto& item : itemField_.items()) { graphics_->drawItem(renderer_.get(), camera_, item); }
        for (const auto& enemy : zombies_.members()) { graphics_->drawZombie(renderer_.get(), camera_, enemy); }
        if (player_) {
            graphics_->drawPlayer(renderer_.get(), *resources_, camera_, *player_);
        }
        for (const auto& shot : shots_) { graphics_->drawShot(renderer_.get(), camera_, shot); }
    }
    menu_->draw(renderer_.get());
    if (flow_.state() == GameState::Playing && player_) {
        graphics_->drawPlayerHealth(renderer_.get(), *resources_, *player_);
        graphics_->drawPlayerAmmo(renderer_.get(), *resources_, *player_);
        graphics_->drawKillCount(renderer_.get(), *resources_, zombies_.killedCount(), flow_.zombieTarget());
        const SDL_FPoint view{viewWidth_, viewHeight_};
        const auto mouse = mousePosition();
        graphics_->drawNearbyItems(renderer_.get(), *resources_, itemField_, itemField_.nearby(arena_, *player_),
            view, mouse);
        if (inventoryOpen_) { graphics_->drawInventory(renderer_.get(), inventory_, view, mouse); }
    }
    if (flow_.state() == GameState::Paused && page_ == MenuPage::Default && player_) {
        graphics_->drawPausedStats(renderer_.get(), *resources_, *player_, zombies_.killedCount(),
            flow_.zombieTarget(), {viewWidth_, viewHeight_});
    }
    require(SDL_RenderPresent(renderer_.get()), "Render present");
}

void Windows::shutdown() {
    running_ = false;
    shots_.clear();
    zombies_ = {};
    itemField_ = {};
    inventory_ = {};
    inventoryOpen_ = false;
    player_.reset();
    menu_.reset();
    graphics_.reset();
    resources_.reset();
    renderer_.reset();
    window_.reset();
    if (ttfInitialized_) { TTF_Quit(); ttfInitialized_ = false; }
    if (sdlInitialized_) { SDL_Quit(); sdlInitialized_ = false; }
    input_.reset();
    clock_.reset(0);
}

void Windows::resetGameInput() {
    input_.reset();
    if (player_) { player_->setMoveDirection({0, 0}); }
}

void Windows::refreshState() {
    resetGameInput();
    menu_->setSize(viewWidth_, viewHeight_);
    menu_->rebuild(flow_.state(), *resources_, renderer_.get(), settings_, page_, menuStatus_.c_str(), setup_);
}

void Windows::applyAction(MenuAction action) {
    bool changed = false;
    switch (action) {
    case MenuAction::Setup:
        page_ = MenuPage::Setup;
        menuStatus_.clear();
        changed = true;
        break;
    case MenuAction::Start: {
        if (page_ != MenuPage::Setup) { break; }
        const auto seed = setup_.seedText.empty() ? std::optional<std::uint32_t>{0} : arena::parseSeed(setup_.seedText);
        if (!seed) {
            menuStatus_ = "请输入 0 到 4294967295 的整数";
            setSeedFocus(true);
            changed = true;
            break;
        }
        changed = flow_.startGame(setup_.zombieCount);
        if (changed) {
            setSeedFocus(false);
            page_ = MenuPage::Default;
            menuStatus_.clear();
            arena_ = arena::Layout(*seed);
            const auto seedLabel = "Seed: " + std::to_string(*seed);
            const auto title = "Zombie Game - " + seedLabel;
            require(SDL_SetWindowTitle(window_.get(), title.c_str()), "Map seed title");
            SDL_Log("%s", seedLabel.c_str());
            player_ = std::make_unique<Player>();
            zombies_ = ZombieGroup(flow_.zombieTarget(), *seed, arena_);
            itemField_ = ItemField(*seed, arena_, *player_);
            inventory_ = {};
            inventoryOpen_ = false;
            shots_.clear();
            clock_.startNewGame();
        }
        break;
    }
    case MenuAction::Resume: changed = flow_.resume(); break;
    case MenuAction::MainMenu:
        changed = flow_.returnToMainMenu();
        if (changed) {
            shots_.clear();
            zombies_ = {};
            itemField_ = {};
            inventory_ = {};
            inventoryOpen_ = false;
            player_.reset();
        }
        break;
    case MenuAction::Settings:
        page_ = MenuPage::Settings;
        menuStatus_.clear();
        changed = true;
        break;
    case MenuAction::Controls:
        if (page_ == MenuPage::Settings) { page_ = MenuPage::Controls; changed = true; }
        break;
    case MenuAction::Back:
        if (page_ == MenuPage::Controls) { page_ = MenuPage::Settings; }
        else {
            setSeedFocus(false);
            page_ = MenuPage::Default;
            menuStatus_.clear();
        }
        changed = true;
        break;
    case MenuAction::Zombies50:
    case MenuAction::Zombies100:
    case MenuAction::Zombies200:
        if (page_ == MenuPage::Setup) {
            setup_.zombieCount = action == MenuAction::Zombies50 ? 50 : action == MenuAction::Zombies100 ? 100 : 200;
            changed = true;
        }
        break;
    case MenuAction::SeedInput: setSeedFocus(true); changed = true; break;
    case MenuAction::Windowed: changeDisplay(false); changed = true; break;
    case MenuAction::Fullscreen: changeDisplay(true); changed = true; break;
    case MenuAction::Quit: running_ = false; break;
    default: break;
    }
    if (changed) { refreshState(); }
}

void Windows::changeDisplay(bool fullscreen) {
    if (!SDL_SetWindowFullscreen(window_.get(), fullscreen) || !SDL_SyncWindow(window_.get()) ||
        ((SDL_GetWindowFlags(window_.get()) & SDL_WINDOW_FULLSCREEN) != 0) != fullscreen) {
        settings_.fullscreen = (SDL_GetWindowFlags(window_.get()) & SDL_WINDOW_FULLSCREEN) != 0;
        menuStatus_ = "显示模式切换失败，请重试";
        return;
    }
    settings_.fullscreen = fullscreen;
    menuStatus_ = settings_.saveDisplay(settingsPath_) ? "显示设置已保存" : "保存失败，下次启动可能无法恢复";
}

bool Windows::finishGame(bool won) {
    if (!running_ || !flow_.finishGame(won)) { return false; }
    refreshState();
    return true;
}

} // namespace zombie
