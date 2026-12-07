#include "zombie/windows.h"
#include "zombie/arena.h"
#include "zombie/player.h"
#include "zombie/zombie.h"
#include <algorithm>
#include <type_traits>
#include "zombie/viewport.h"
#include <SDL3_image/SDL_image.h>
#include <cmath>
#include <iostream>
#include <fstream>
#include <limits>
#include <queue>
#include <stdexcept>
#include <thread>
#include <vector>

namespace {
const zombie::arena::Layout openArena;

void check(bool condition, const char* message) {
    if (!condition) { throw std::runtime_error(message); }
}

void testClock() {
    for (int fps : {30, 60, 144}) {
        zombie::FixedStep clock;
        int count = 0;
        for (int frame = 0; frame < fps * 2; ++frame) {
            clock.advance(1.0 / fps, [&](double dt) {
                check(std::abs(dt - 1.0 / 60) < 1e-12, "Fixed dt");
                ++count;
            });
        }
        check(count == 120, "Render rate changed logic rate");
    }
    zombie::FixedStep clock;
    int count = 0;
    clock.advance(5, [&](double) { ++count; });
    check(count == 15, "Long stall must cap catch-up");
    clock.advance(0.01, [&](double) { ++count; });
    clock.reset();
    clock.advance(0.01, [&](double) { ++count; });
    check(count == 15, "Reset must discard accumulated time");
}

void testPauseClock() {
    zombie::GameClock clock;
    zombie::GameFlow flow;
    check(flow.startGame(), "Start clock test session");
    int steps = 0;
    double cooldown = 0.1;
    auto update = [&](double dt) {
        ++steps;
        flow.update(dt);
        cooldown -= dt;
    };
    clock.reset(0);
    clock.setRunning(true);
    clock.advanceTo(10'000'000, update); // 暂停前累计 10 ms，不足一步。
    check(steps == 0, "Substep must remain pending");
    flow.pause();
    clock.setRunning(false);
    clock.advanceTo(5'000'000'000, update);
    clock.advanceTo(10'000'000'000, update); // 包括停留在设置页的时间。
    check(steps == 0 && flow.playTime() == 0 && cooldown == 0.1, "Pause must freeze game time and cooldown");
    flow.resume();
    clock.setRunning(true);
    clock.advanceTo(10'006'000'000, update);
    check(steps == 0, "Resume must not catch up paused wall time");
    clock.advanceTo(10'006'666'667, update);
    check(steps == 1 && std::abs(flow.playTime() - zombie::FixedStep::interval) < 1e-12,
        "Resume must use the saved 10 ms remainder");
    check(std::abs(cooldown - (0.1 - zombie::FixedStep::interval)) < 1e-12, "Cooldown continues from saved progress");

    // 对比连续运行与反复暂停：活跃时间相同，逻辑步数及最终余量必须相同。
    zombie::GameClock continuous, interrupted;
    continuous.reset(0);
    interrupted.reset(0);
    continuous.setRunning(true);
    interrupted.setRunning(true);
    std::uint64_t activeTime = 0, wallTime = 0;
    int continuousSteps = 0, interruptedSteps = 0;
    auto countContinuous = [&](double) { ++continuousSteps; };
    auto countInterrupted = [&](double) { ++interruptedSteps; };
    for (int i = 0; i < 100; ++i) {
        activeTime += 5'000'000;
        wallTime += 5'000'000;
        continuous.advanceTo(activeTime, countContinuous);
        interrupted.advanceTo(wallTime, countInterrupted);
        interrupted.setRunning(false);
        wallTime += 2'000'000'000;
        interrupted.advanceTo(wallTime, countInterrupted);
        interrupted.setRunning(true);
        check(continuousSteps == interruptedSteps, "Repeated pause loses active time");
    }
    check(interruptedSteps == 30, "500 ms active time must produce 30 steps");
    continuous.advanceTo(activeTime + 16'666'667, countContinuous);
    interrupted.advanceTo(wallTime + 16'666'667, countInterrupted);
    check(continuousSteps == 31 && interruptedSteps == 31, "Pause must preserve residual phase");

    // 新一局才清空余量；迟到的事件不能倒退时间。
    clock.reset(0);
    clock.setRunning(true);
    steps = 0;
    clock.advanceTo(10'000'000, update);
    clock.startNewGame();
    clock.advanceTo(16'000'000, update);
    check(steps == 0, "New game must clear old remainder");
    clock.advanceTo(5'000'000, update);
    clock.advanceTo(20'000'000, update);
    check(steps == 0, "Stale timestamps must not double count time");
    clock.advanceTo(26'666'667, update);
    check(steps == 1, "New game clock must advance normally");
}

void testActors() {
    static_assert(std::is_abstract_v<zombie::Entity>);
    static_assert(std::has_virtual_destructor_v<zombie::Entity>);
    zombie::Player player;
    check(player.position().x == 320 && player.position().y == 240 && player.facingAngle() == 0,
        "Player spawns at the configured center with the gun facing right");
    const auto spawnBounds = player.collisionBounds();
    check(spawnBounds.x == 304 && spawnBounds.y == 224 && spawnBounds.w == 32 && spawnBounds.h == 32,
        "Collision bounds must be centered on spawn");
    zombie::Player customized({80, 90}, {150, 220});
    check(customized.health() == 150 && customized.maxHealth() == 150 && customized.moveSpeed() == 220 &&
        player.health() == 100 && player.moveSpeed() == 180, "Player attributes are independently configurable");
    customized.setPosition({100, 120});
    customized.aimAt({100, 220});
    customized.setVelocity({220, 0});
    customized.update(1, openArena);
    const auto movedBounds = customized.collisionBounds();
    check(movedBounds.x == 304 && movedBounds.y == 104 && movedBounds.w == 32 && movedBounds.h == 32,
        "Bounds follow movement and remain axis aligned");
    zombie::Zombie enemy({740, 100});
    zombie::Entity& playerEntity = player;
    zombie::Entity& enemyEntity = enemy;
    check(playerEntity.spriteId() == zombie::SpriteId::player &&
        enemyEntity.spriteId() == zombie::SpriteId::zombie, "Derived actors select their own sprite");
    playerEntity.setPosition({400, 300});
    enemyEntity.setVelocity({-10, 0});
    check(player.position().x == 400 && enemy.position().x == 740 && player.velocity().x == 0,
        "Shared interface must preserve separate actor data");
    check(player.ammo() == 100 && enemy.type() == zombie::ZombieType::basic,
        "Actor specific data");
    check(player.health() == 100 && enemy.health() == 100 && player.moveSpeed() == 180 && enemy.moveSpeed() == 90,
        "Initial actor parameters");
    std::unique_ptr<zombie::Entity> actor = std::make_unique<zombie::Player>();
    check(actor->spriteId() == zombie::SpriteId::player, "Base pointer dispatch");
    actor = std::make_unique<zombie::Zombie>();
    check(actor->spriteId() == zombie::SpriteId::zombie, "Replace actor through virtual destructor");
}

void testZombieChase() {
    using namespace zombie;
    Zombie enemy({100, 100}, ZombieType::basic, {125, 72, 100, 5});
    Player target({160, 180});
    enemy.updateAgainst(target, 0.25, openArena);
    check(enemy.health() == 125 && enemy.maxHealth() == 125 &&
        std::abs(enemy.position().x - 110.8f) < 0.001f && std::abs(enemy.position().y - 114.4f) < 0.001f,
        "A zombie at the perception limit advances directly toward its target at its own speed");
    target.setPosition({400, 400});
    const auto before = enemy.position();
    enemy.updateAgainst(target, 0.25, openArena);
    check(enemy.position().x == before.x && enemy.position().y == before.y && enemy.velocity().x == 0 &&
        enemy.velocity().y == 0, "Moving past the perception limit stops an active chase");

    const arena::Layout layout(0);
    const auto& wall = layout.walls().front();
    const float wallY = wall.y + wall.h / 2;
    enemy.setPosition({wall.x - 24, wallY});
    target.setPosition({wall.x + wall.w + 24, wallY});
    check(layout.canOccupy(enemy.position(), enemy.size()) && layout.canOccupy(target.position(), target.size()) &&
        !layout.hasLineOfSight(enemy.position(), target.position()) && !layout.hasLineOfSight(target.position(), enemy.position()),
        "A wall blocks sight from either direction between two open positions");
    enemy = Zombie(enemy.position());
    enemy.setMoveDirection({1, 0});
    enemy.updateAgainst(target, 0.25, layout);
    check(enemy.position().x == wall.x - 24 && enemy.velocity().x == 0, "A blocked line of sight stops pursuit");
    target.setPosition({wall.x - 24, wallY + 64});
    enemy.updateAgainst(target, 0.25, layout);
    check(enemy.position().y > wallY && enemy.velocity().x == 0, "A clear line of sight resumes pursuit");
    check(layout.hasLineOfSight({wall.x - 64, wallY}, {wall.x - 32, wallY}),
        "A wall behind the target does not block the finite sight segment");
    enemy.setPosition({wall.x - enemy.size().x / 2, wallY});
    enemy.setVelocity({90, 45});
    enemy.update(0.25, layout);
    check(std::abs(enemy.facingAngle() - 90) < 0.001 && enemy.position().y > wallY,
        "The zombie faces its actual movement along the wall");
}

void testZombieWander() {
    using namespace zombie;
    const SDL_FPoint start{320, 240};
    Player target({1000, 550});
    Zombie enemy(start), repeated(start), other(start, ZombieType::basic, {}, 7);
    auto tick = [&](Zombie& actor) { actor.updateAgainst(target, FixedStep::interval, openArena); };
    for (int i = 0; i < 149; ++i) { tick(enemy); tick(repeated); tick(other); }
    check(enemy.position().x == start.x && enemy.position().y == start.y, "A wandering zombie waits before moving");
    tick(enemy);
    tick(repeated);
    tick(other);
    const auto moving = enemy.position();
    check(std::abs(std::hypot(moving.x - start.x, moving.y - start.y) - 0.75f) < 0.001f &&
        repeated.position().x == moving.x && repeated.position().y == moving.y &&
        (other.position().x != moving.x || other.position().y != moving.y),
        "The seed chooses a direction and the zombie wanders at half chase speed");

    target.setPosition({moving.x, moving.y + 100});
    tick(enemy);
    check(enemy.position().x == moving.x && enemy.position().y == moving.y + 1.5f &&
        std::abs(enemy.facingAngle() - 90) < 0.001, "Spotting the player interrupts a wander immediately");

    target.setPosition({1000, 550});
    for (int i = 0; i < 90; ++i) { tick(repeated); }
    const auto rested = repeated.position();
    const float travel = std::hypot(rested.x - start.x, rested.y - start.y);
    check(travel >= 35.9f && travel <= 63.1f, "A wander covers one short distance");
    for (int i = 0; i < 60; ++i) { tick(repeated); }
    check(repeated.position().x == rested.x && repeated.position().y == rested.y, "The zombie pauses after wandering");
}

void testZombieContact() {
    using namespace zombie;
    Player player({320, 240});
    Zombie enemy({348, 240});
    auto tick = [&] {
        player.update(FixedStep::interval, openArena);
        enemy.updateAgainst(player, FixedStep::interval, openArena);
    };
    tick();
    check(player.health() == 95 && player.visualState() == VisualState::hurt, "First contact applies five damage");
    const auto contactPosition = enemy.position();
    for (int i = 0; i < 29; ++i) { tick(); }
    check(player.health() == 95 && enemy.position().x == contactPosition.x, "Contact waits for the cooldown without stacking actors");
    tick();
    check(player.health() == 90, "Continuous contact applies the next hit after 30 fixed steps");

    player.setPosition({800, 240});
    for (int i = 0; i < 60; ++i) { tick(); }
    check(player.health() == 90, "Leaving contact stops damage");
    player.setPosition({enemy.position().x - 27, enemy.position().y});
    tick();
    check(player.health() == 85, "Contact after the cooldown applies damage immediately");
    for (int i = 0; i < 17 * 30; ++i) { tick(); }
    check(player.health() == 0 && player.visualState() == VisualState::dead, "Repeated contact takes health to zero");
}

void testCamera() {
    zombie::Camera camera;
    zombie::Player player;
    const SDL_FRect landmark{640, 480, 64, 64};
    camera.follow(player.position(), 960, 720);
    check(camera.position().x == -160 && camera.position().y == -120,
        "Camera must allow negative coordinates without boundary clamping");
    auto before = camera.worldToScreen(landmark);
    player.setPosition({420, 190});
    camera.follow(player.position(), 960, 720);
    auto after = camera.worldToScreen(landmark);
    check(after.x == before.x - 100 && after.y == before.y + 50 && landmark.x == 640 && landmark.y == 480,
        "World objects must scroll opposite to player displacement without changing world data");
    for (const auto view : {SDL_FPoint{960, 720}, SDL_FPoint{1280, 720}, SDL_FPoint{960, 1280}}) {
        camera.follow(player.position(), view.x, view.y);
        const auto drawn = camera.worldToScreen(player.collisionBounds());
        check(drawn.x + drawn.w / 2 == view.x / 2 && drawn.y + drawn.h / 2 == view.y / 2 &&
            drawn.w == 32 && drawn.h == 32, "Player stays centered at unchanged size after viewport resize");
    }
    check(player.position().x == 420 && player.position().y == 190,
        "Camera follow must not modify player world position");
    player = zombie::Player{};
    camera.follow(player.position(), 960, 720);
    check(camera.position().x == -160 && camera.position().y == -120,
        "Following a new player must discard the previous camera offset");
}

void testPlayerControls() {
    for (int fps : {30, 60, 144}) {
        for (const auto direction : {SDL_FPoint{1, 0}, {-1, 0}, {0, 1}, {0, -1},
                {1, 1}, {1, -1}, {-1, 1}, {-1, -1}}) {
            const SDL_FPoint start{300, 208};
            zombie::Player player(start);
            zombie::FixedStep clock;
            player.setMoveDirection(direction);
            for (int frame = 0; frame < fps; ++frame) {
                clock.advance(1.0 / fps, [&](double dt) { player.update(dt, openArena); });
            }
            check(std::abs(std::hypot(player.position().x - start.x, player.position().y - start.y) - 180) < 0.001,
                "Cardinal and diagonal movement must cover 180 units per second at every render rate");
        }
    }
    zombie::Input input;
    zombie::Player player({0, 0}, {100, 220});
    auto key = [&](SDL_Scancode code, bool down) {
        SDL_Event e{};
        e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
        e.key.scancode = code;
        input.handleEvent(e);
        player.setMoveDirection(input.movementDirection());
    };
    key(SDL_SCANCODE_W, true);
    key(SDL_SCANCODE_D, true);
    check(player.velocity().x > 0 && player.velocity().y < 0 &&
        std::abs(std::hypot(player.velocity().x, player.velocity().y) - 220) < 0.001,
        "W+D uses the configured speed toward top right");
    key(SDL_SCANCODE_S, true);
    check(player.velocity().x == 220 && player.velocity().y == 0, "W/S cancel independently");
    key(SDL_SCANCODE_A, true);
    check(player.velocity().x == 0 && player.velocity().y == 0, "Opposite keys cancel");
    key(SDL_SCANCODE_A, false);
    key(SDL_SCANCODE_D, false);
    check(player.velocity().x == 0 && player.velocity().y == 0, "Released keys stop movement");
    key(SDL_SCANCODE_S, false);
    input.reset();
    player.setMoveDirection(input.movementDirection());
    player.update(1, openArena);
    check(player.position().x == 0 && player.position().y == 0, "Input reset stops held movement");

    const SDL_FPoint targets[] = {{100, 0}, {0, 100}, {-100, 0}, {0, -100}, {100, 100}};
    const double angles[] = {0, 90, 180, -90, 45};
    for (int i = 0; i < 5; ++i) {
        player.aimAt(targets[i]);
        check(std::abs(player.facingAngle() - angles[i]) < 1e-6, "Aim uses clockwise degrees from right");
    }
    player.aimAt(player.position());
    check(player.facingAngle() == 45, "Overlapping cursor preserves the player facing angle");
    zombie::Camera camera;
    for (auto position : {SDL_FPoint{320, 240}, {-500, -800}, {1800, 900}}) {
        player.setPosition(position);
        for (auto view : {SDL_FPoint{960, 720}, {1280, 720}, {960, 1280}}) {
            camera.follow(position, view.x, view.y);
            player.aimAt(camera.screenToWorld({view.x / 2 + 100, view.y / 2 - 100}));
            check(std::abs(player.facingAngle() + 45) < 1e-6, "Aim remains correct after camera movement and resize");
        }
    }
}

void testArenaCollision() {
    zombie::Player player({320, 240});
    zombie::Zombie enemy({740, 100});
    const zombie::arena::Layout layout(42);
    const auto& wall = layout.walls().front();
    const auto& map = zombie::arena::bounds;
    for (auto* actor : {static_cast<zombie::Entity*>(&player), static_cast<zombie::Entity*>(&enemy)}) {
        const float halfWidth = actor->size().x / 2;
        const float halfHeight = actor->size().y / 2;
        auto drive = [&](SDL_FPoint start, SDL_FPoint displacement, SDL_FPoint expected,
                         const zombie::arena::Layout& activeMap) {
            check(activeMap.canOccupy(start, actor->size()), "Collision test starts on open ground");
            actor->setPosition(start);
            actor->setVelocity(displacement);
            actor->update(1, activeMap);
            check(actor->position().x == expected.x && actor->position().y == expected.y &&
                activeMap.canOccupy(actor->position(), actor->size()), "Actor stops at the correct wall or map edge");
        };
        const float wallRight = wall.x + wall.w;
        const float wallBottom = wall.y + wall.h;
        drive({wall.x - 24, wall.y + 32}, {500, 32}, {wall.x - halfWidth, wall.y + 64}, layout);
        drive({wall.x - halfWidth, wall.y + 64}, {500, 0}, {wall.x - halfWidth, wall.y + 64}, layout);
        drive({wallRight + 24, wall.y + 32}, {-500, 0}, {wallRight + halfWidth, wall.y + 32}, layout);
        drive({wall.x + 32, wall.y - 24}, {0, 500}, {wall.x + 32, wall.y - halfHeight}, layout);
        drive({wall.x + 32, wallBottom + 24}, {0, -500}, {wall.x + 32, wallBottom + halfHeight}, layout);
        drive({320, 240}, {-2000, -2000}, {map.x + halfWidth, map.y + halfHeight}, openArena);
        drive({1000, 550}, {2000, 2000}, {map.x + map.w - halfWidth, map.y + map.h - halfHeight}, openArena);
    }
}

void testArenaSeeds() {
    namespace arena = zombie::arena;
    check(arena::parseSeed("0") == 0u && arena::parseSeed("4294967295") == std::numeric_limits<std::uint32_t>::max() &&
        !arena::parseSeed("4294967296") && !arena::parseSeed("-1") && !arena::parseSeed("1x"), "Seed input range");
    const arena::Layout first(42), repeated(42), different(43);
    auto equalRect = [](const SDL_FRect& a, const SDL_FRect& b) {
        return a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h;
    };
    check(std::equal(first.walls().begin(), first.walls().end(), repeated.walls().begin(), repeated.walls().end(), equalRect),
        "The same seed reproduces the same walls in the same order");
    check(!std::equal(first.walls().begin(), first.walls().end(), different.walls().begin(), different.walls().end(), equalRect),
        "Different seeds can change both wall positions and shapes");

    const zombie::Player player;
    const zombie::Zombie enemy;
    auto checkSpawns = [&](const arena::Layout& layout) {
        check(layout.walls().size() == 8, "Each sector contributes one wall");
        check(layout.canOccupy(player.position(), player.size()) && layout.canOccupy({64, 64}, player.size()),
            "The player spawn and reserved ammo area stay open");
        for (int y = arena::zombieSpawnMinY; y <= arena::zombieSpawnMaxY; ++y) {
            check(layout.canOccupy({static_cast<float>(arena::zombieSpawnX), static_cast<float>(y)}, enemy.size()),
                "The entire spawn line fits a zombie without hitting walls or edges");
        }
    };
    for (std::uint32_t seed = 0; seed < 64; ++seed) { checkSpawns(arena::Layout(seed)); }
    checkSpawns(arena::Layout(std::numeric_limits<std::uint32_t>::max()));
}

void testArenaConnectivity(const zombie::arena::Layout& layout) {
    namespace arena = zombie::arena;
    const zombie::Player player;
    const zombie::Zombie enemy;
    const auto& ammo = arena::ammoSpawnArea;
    check(ammo.x == 0 && ammo.y == 0 && ammo.w == 640 && ammo.h == 480, "Ammo spawn coordinates stay fixed");
    check(arena::zombieSpawnX == 740 && arena::zombieSpawnMinY == 0 && arena::zombieSpawnMaxY == 479,
        "Zombie spawn coordinates stay fixed");

    // 墙面、地图边缘和碰撞框半宽都对齐到 4 单位，沿网格测试两个尺寸的连通性。
    constexpr int step = 4;
    constexpr int columns = static_cast<int>(arena::bounds.w) / step + 1;
    constexpr int rows = static_cast<int>(arena::bounds.h) / step + 1;
    for (const auto size : {player.size(), enemy.size()}) {
        std::array<std::array<bool, columns>, rows> reached{};
        std::queue<SDL_Point> frontier;
        auto visit = [&](SDL_Point cell) {
            if (cell.x < 0 || cell.x >= columns || cell.y < 0 || cell.y >= rows || reached[cell.y][cell.x]) {
                return;
            }
            const SDL_FPoint center{arena::bounds.x + cell.x * step, arena::bounds.y + cell.y * step};
            if (layout.canOccupy(center, size)) {
                reached[cell.y][cell.x] = true;
                frontier.push(cell);
            }
        };
        visit({static_cast<int>(player.position().x - arena::bounds.x) / step,
            static_cast<int>(player.position().y - arena::bounds.y) / step});
        while (!frontier.empty()) {
            const auto cell = frontier.front();
            frontier.pop();
            visit({cell.x - 1, cell.y}); visit({cell.x + 1, cell.y});
            visit({cell.x, cell.y - 1}); visit({cell.x, cell.y + 1});
        }

        int supplyPositions = 0;
        for (int row = 0; row < rows; ++row) {
            for (int col = 0; col < columns; ++col) {
                const SDL_FPoint center{arena::bounds.x + col * step, arena::bounds.y + row * step};
                check(reached[row][col] == layout.canOccupy(center, size), "No open passage is isolated from the player spawn");
                if (reached[row][col] && center.x >= ammo.x && center.x < ammo.x + ammo.w &&
                    center.y >= ammo.y && center.y < ammo.y + ammo.h) {
                    ++supplyPositions;
                }
            }
        }
        check(supplyPositions > 0, "Fixed supply area offers reachable positions");
    }
}

void testMovementIndependentOfAim() {
    zombie::Player player;
    zombie::Input input;
    const auto start = player.position();
    const SDL_Scancode keys[] = {SDL_SCANCODE_W, SDL_SCANCODE_A, SDL_SCANCODE_S, SDL_SCANCODE_D};
    const SDL_FPoint directions[] = {{0, -1}, {-1, 0}, {0, 1}, {1, 0}};
    for (int index = 0; index < 4; ++index) {
        input.reset();
        SDL_Event event{};
        event.type = SDL_EVENT_KEY_DOWN;
        event.key.scancode = keys[index];
        input.handleEvent(event);
        for (const auto aim : directions) {
            player.setPosition(start);
            player.aimAt({start.x + aim.x * 100, start.y + aim.y * 100});
            player.setMoveDirection(input.movementDirection());
            player.update(0.1, openArena);
            check(player.position().x == start.x + 18 * directions[index].x &&
                player.position().y == start.y + 18 * directions[index].y,
                "Each WASD key moves along a fixed axis at every facing angle");
        }
    }
}

void testWeaponModel() {
    zombie::Player player({100, 100});
    auto model = player.weaponModel();
    model.attachment = {10, 2}; model.grip = {3, 4}; model.muzzle = {23, 4};
    model.texturePath = "images/custom-rifle.png";
    player.setWeaponModel(model);
    player.aimAt({100, 200});
    const auto muzzle = player.weaponMuzzlePosition();
    check(std::abs(muzzle.x - 98) < 0.001 && std::abs(muzzle.y - 130) < 0.001,
        "Weapon grip and muzzle rotate with aim");
    check(player.weaponModel().texturePath == model.texturePath && player.ammo() == 100 && player.health() == 100,
        "Replacing weapon appearance preserves gameplay data");
    model.size.x = -1;
    bool rejected = false;
    try { player.setWeaponModel(model); } catch (const std::invalid_argument&) { rejected = true; }
    check(rejected && player.weaponModel().size.x > 0, "Invalid model does not replace equipped appearance");

    const zombie::arena::Layout layout(42);
    const auto& wall = layout.walls().front();
    player = zombie::Player({wall.x - 32, wall.y + 32});
    player.aimAt({wall.x, player.position().y});
    player.setMoveDirection({1, 0});
    player.update(1, layout);
    const auto bounds = player.collisionBounds();
    check(bounds.x + bounds.w == wall.x && player.weaponMuzzlePosition().x > wall.x,
        "Aiming through a wall does not stop the square from reaching the wall");
    player.aimAt({player.position().x, wall.y + 250});
    player.update(1, layout);
    check(player.collisionBounds().x == bounds.x && player.collisionBounds().y == bounds.y,
        "Rotating the weapon at a wall does not change collision");
}

void testActorDrawing() {
    check(SDL_Init(SDL_INIT_VIDEO) && TTF_Init(), SDL_GetError());
    {
        std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> surface(
            SDL_CreateSurface(256, 192, SDL_PIXELFORMAT_RGBA32), SDL_DestroySurface);
        check(surface != nullptr, SDL_GetError());
        std::unique_ptr<SDL_Renderer, zombie::SdlDeleter> renderer(SDL_CreateSoftwareRenderer(surface.get()));
        check(renderer != nullptr, SDL_GetError());

        zombie::Resources resources(renderer.get());
        zombie::GameGraphics graphics;
        graphics.load(resources);
        zombie::Camera camera;
        zombie::Player player({80, 80});
        zombie::Zombie enemy({200, 80});
        auto clear = [&] {
            check(SDL_SetRenderDrawColor(renderer.get(), 24, 28, 34, 255) &&
                SDL_RenderClear(renderer.get()), SDL_GetError());
        };
        auto present = [&] { check(SDL_RenderPresent(renderer.get()), SDL_GetError()); };
        auto render = [&] {
            clear();
            graphics.drawPlayer(renderer.get(), resources, camera, player);
            graphics.drawZombie(renderer.get(), camera, enemy);
            present();
        };
        auto pixels = [&](int left, int top, int width, int height) {
            std::vector<Uint32> result;
            for (int y = top; y < top + height; ++y) {
                for (int x = left; x < left + width; ++x) {
                    Uint8 red, green, blue, alpha;
                    check(SDL_ReadSurfacePixel(surface.get(), x, y, &red, &green, &blue, &alpha), SDL_GetError());
                    result.push_back((static_cast<Uint32>(red) << 16) | (static_cast<Uint32>(green) << 8) | blue);
                }
            }
            return result;
        };
        auto actorPixels = [&](const zombie::Entity& entity) {
            const auto bounds = entity.collisionBounds();
            return pixels(static_cast<int>(bounds.x), static_cast<int>(bounds.y),
                static_cast<int>(bounds.w), static_cast<int>(bounds.h));
        };
        auto hasDrawing = [&](int left, int top, int width, int height) {
            const auto area = pixels(left, top, width, height);
            return std::any_of(area.begin(), area.end(), [](Uint32 color) { return color != 0x181c22; });
        };

        render();
        const auto upperBodyFacingRight = pixels(66, 68, 10, 10);
        const auto zombieFacingRight = actorPixels(enemy);
        check(hasDrawing(188, 68, 24, 24) && !hasDrawing(184, 64, 2, 2),
            "The zombie uses a visible torso with transparent corners");
        check(hasDrawing(96, 81, 9, 7) && !hasDrawing(73, 96, 10, 9),
            "The normal model draws a gun facing right");
        player.aimAt({80, 160});
        enemy.setVelocity({0, 45});
        enemy.update(0.1, openArena);
        enemy.setPosition({200, 80});
        render();
        check(pixels(66, 68, 10, 10) != upperBodyFacingRight &&
            !hasDrawing(96, 81, 9, 7) && hasDrawing(73, 96, 10, 9),
            "The torso and gun both rotate toward the cursor");
        check(actorPixels(enemy) != zombieFacingRight, "The zombie torso turns with its actual movement");

        const auto normalPlayer = actorPixels(player);
        const auto normalEnemy = actorPixels(enemy);
        const auto normalGun = pixels(73, 96, 10, 9);
        player.takeDamage(20);
        enemy.takeDamage(20);
        check(player.health() == 80 && enemy.health() == 80 && player.visualState() == zombie::VisualState::hurt &&
            enemy.visualState() == zombie::VisualState::hurt, "Nonlethal damage selects the hurt sprites");
        render();
        const auto hurtPlayer = actorPixels(player);
        check(hurtPlayer != normalPlayer, "The player torso changes color when hurt");
        check(pixels(73, 96, 10, 9) == normalGun, "The equipped gun keeps its color and position");
        check(std::equal(normalPlayer.begin(), normalPlayer.end(), hurtPlayer.begin(), [](Uint32 normal, Uint32 hurt) {
            // 红色通道仅允许半透明边缘混合时的舍入误差。
            return std::abs(static_cast<int>(normal >> 16) - static_cast<int>(hurt >> 16)) <= 2;
        }), "The player hurt state keeps the same legless silhouette and facing");
        const auto hurtEnemy = actorPixels(enemy);
        check(hurtEnemy != normalEnemy && std::equal(normalEnemy.begin(), normalEnemy.end(), hurtEnemy.begin(),
            [](Uint32 normal, Uint32 hurt) {
                return std::abs(static_cast<int>(normal >> 16) - static_cast<int>(hurt >> 16)) <= 2;
            }), "Zombie damage tints the same torso silhouette");
        player.update(0.2, openArena);
        enemy.setVelocity({});
        enemy.update(0.2, openArena);
        render();
        check(actorPixels(player) == normalPlayer && actorPixels(enemy) == normalEnemy,
            "Actors return to their normal images when the hurt timer expires");

        player.takeDamage(200);
        enemy.takeDamage(200);
        player.setMoveDirection({1, 0});
        player.aimAt({200, 80});
        player.update(1, openArena);
        check(player.health() == 0 && enemy.health() == 0 &&
            player.visualState() == zombie::VisualState::dead && enemy.visualState() == zombie::VisualState::dead &&
            player.position().x == 80 && player.position().y == 80 && player.facingAngle() == 90,
            "Lethal damage selects the death sprites and freezes the player's pose");
        render();
        const auto deadPlayer = actorPixels(player);
        const auto deadEnemy = actorPixels(enemy);
        clear();
        graphics.sprite(player.spriteId()).draw(renderer.get(), player.collisionBounds(), player.facingAngle());
        present();
        check(actorPixels(player) == deadPlayer && deadPlayer != normalPlayer &&
            deadEnemy != normalEnemy && deadEnemy != hurtEnemy, "Death selects the player death art and darkens the zombie torso");

        zombie::Player healthDisplay;
        auto drawHealth = [&] {
            clear();
            graphics.drawPlayerHealth(renderer.get(), resources, healthDisplay);
            present();
        };
        drawHealth();
        constexpr Uint32 redFill = 0xa72f35, darkTrack = 0x2f181b;
        check(pixels(216, 27, 1, 1).front() == redFill, "A full bar reaches the far edge");
        const auto fullText = pixels(90, 31, 70, 14);
        healthDisplay.takeDamage(45);
        drawHealth();
        check(pixels(130, 27, 1, 1).front() == redFill && pixels(133, 27, 1, 1).front() == darkTrack,
            "A bar at 55 health fills 55 percent of its track");
        const auto partialText = pixels(90, 31, 70, 14);
        const auto whiteGlyphs = [](const auto& image) {
            std::vector<bool> mask;
            for (const Uint32 color : image) { mask.push_back((color & 0xffU) > 160); }
            return mask;
        };
        check(whiteGlyphs(fullText) != whiteGlyphs(partialText), "The centered health label changes with current health");
        healthDisplay.takeDamage(100);
        drawHealth();
        check(pixels(27, 27, 1, 1).front() == darkTrack, "At zero health there is no red fill");
    }
    TTF_Quit();
    SDL_Quit();
}

void testInput() {
    zombie::Input input;
    SDL_Event event{};
    event.type = SDL_EVENT_KEY_DOWN;
    event.key.scancode = SDL_SCANCODE_W;
    input.handleEvent(event);
    check(input.key(SDL_SCANCODE_W).pressed && input.key(SDL_SCANCODE_W).held, "Key press");
    input.finishStep();
    event.key.repeat = true;
    input.handleEvent(event);
    check(!input.key(SDL_SCANCODE_W).pressed && input.key(SDL_SCANCODE_W).held, "Key repeat");
    event.key.repeat = false;
    event.type = SDL_EVENT_KEY_UP;
    input.handleEvent(event);
    check(input.key(SDL_SCANCODE_W).released && !input.key(SDL_SCANCODE_W).held, "Key release");
    input.finishStep();
    event.type = SDL_EVENT_KEY_DOWN;
    input.handleEvent(event);
    event.type = SDL_EVENT_KEY_UP;
    input.handleEvent(event);
    check(input.key(SDL_SCANCODE_W).pressed && input.key(SDL_SCANCODE_W).released, "Short tap lost");
    event = {};
    event.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    event.button.button = SDL_BUTTON_LEFT;
    event.button.x = 25;
    event.button.y = 40;
    input.handleEvent(event);
    check(input.mouseButton(SDL_BUTTON_LEFT).held && input.mouseX() == 25 && input.mouseY() == 40,
        "Mouse input");
    event.type = SDL_EVENT_WINDOW_FOCUS_LOST;
    input.handleEvent(event);
    check(!input.mouseButton(SDL_BUTTON_LEFT).held && !input.key(SDL_SCANCODE_W).pressed,
        "Focus loss must clear input");
}

void testResources() {
    check(SDL_Init(SDL_INIT_VIDEO), SDL_GetError());
    check(TTF_Init(), SDL_GetError());
    {
        std::unique_ptr<SDL_Window, zombie::SdlDeleter> window(SDL_CreateWindow("test", 64, 64, 0));
        check(window != nullptr, SDL_GetError());
        std::unique_ptr<SDL_Renderer, zombie::SdlDeleter> renderer(SDL_CreateRenderer(window.get(), nullptr));
        check(renderer != nullptr, SDL_GetError());
        zombie::Resources resources(renderer.get());
        const auto expectedRoot = std::filesystem::u8path(SDL_GetBasePath()) / "assets";
        check(resources.root().is_absolute() && resources.root() == expectedRoot,
            "Resources must resolve relative to the executable");
        check(resources.texture("images/atlas.png") != nullptr, "Bundled atlas");
        check(resources.font("images/ui.ttf", 18) != nullptr, "Bundled font");
        for (const char* notice : {"NOTICE.md", "licenses/wenquanyi/GPL-2.0.txt",
                 "licenses/wenquanyi/README.upstream", "licenses/wenquanyi/AUTHORS",
                 "licenses/wenquanyi/GFDL-1.2.txt", "licenses/wenquanyi/upstream-source.zip"}) {
            check(std::filesystem::is_regular_file(resources.root() / "images" / notice),
                "Bundled asset notices or font source missing");
        }
        std::filesystem::create_directories(resources.root());
        const auto fixture = resources.root() / "runtime-test.bmp";
        SDL_Surface* surface = SDL_CreateSurface(2, 2, SDL_PIXELFORMAT_RGBA32);
        check(surface != nullptr, SDL_GetError());
        const bool saved = SDL_SaveBMP(surface, fixture.u8string().c_str());
        SDL_DestroySurface(surface);
        check(saved, "Save texture fixture");
        auto* texture = resources.texture("runtime-test.bmp");
        check(texture == resources.texture("runtime-test.bmp"), "Texture cache");
        resources.clear();
        check(resources.texture("runtime-test.bmp") != nullptr, "Reload after clear");
        bool failed = false;
        try { resources.texture("missing-test-texture.png"); } catch (const std::runtime_error&) { failed = true; }
        check(failed, "Missing texture must report failure");
        failed = false;
        try { resources.font("missing-test-font.ttf", 18); } catch (const std::runtime_error&) { failed = true; }
        check(failed, "Missing font must report failure");
        std::filesystem::remove(fixture);
    }
    TTF_Quit();
    SDL_Quit();
}

void testLifecycle() {
    zombie::Windows window;
    for (Uint32 closeEvent : {SDL_EVENT_QUIT, SDL_EVENT_WINDOW_CLOSE_REQUESTED}) {
        // 从另一个线程投递关闭事件，主线程实际完成初始化、事件循环和渲染。
        std::thread stop([closeEvent] {
            SDL_Delay(200);
            SDL_Event event{};
            event.type = closeEvent;
            SDL_PushEvent(&event);
        });
        const int result = window.run();
        stop.join();
        check(result == 0, "Window lifecycle failed");
        check(SDL_WasInit(0) == 0 && TTF_WasInit() == 0, "Subsystem leak");
    }
    SDL_SetHintWithPriority(SDL_HINT_RENDER_DRIVER, "nonexistent-test-renderer", SDL_HINT_OVERRIDE);
    check(window.run() == 1, "Initialization failure exit code");
    check(SDL_WasInit(0) == 0 && TTF_WasInit() == 0, "Partial initialization leak");
    SDL_ResetHint(SDL_HINT_RENDER_DRIVER);
}

void testPauseSettingsFlow() {
    for (bool escapeBack : {false, true}) {
        zombie::Windows window(0u);
        std::thread events([escapeBack] {
            SDL_Delay(200);
            auto sendKey = [](SDL_Scancode key, bool repeat = false) {
                SDL_Event e{};
                e.type = SDL_EVENT_KEY_DOWN;
                e.key.scancode = key;
                e.key.repeat = repeat;
                SDL_PushEvent(&e);
            };
            auto click = [](float x, float y) {
                SDL_Event e{};
                e.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
                e.button.button = SDL_BUTTON_LEFT;
                e.button.x = x; e.button.y = y;
                SDL_PushEvent(&e);
                e.type = SDL_EVENT_MOUSE_BUTTON_UP;
                SDL_PushEvent(&e);
            };
            SDL_Event e{};
            e.type = SDL_EVENT_WINDOW_FOCUS_GAINED;
            SDL_PushEvent(&e);
            click(480, 450); // 主菜单 -> 设置
            click(480, 448); // 设置 -> 键位
            if (escapeBack) { sendKey(SDL_SCANCODE_ESCAPE); }
            else { click(48, 48); }
            click(48, 48); // 设置 -> 主菜单
            click(480, 380); // 开始游戏
            click(480, 542); // 开局配置 -> 进入游戏
            sendKey(SDL_SCANCODE_P);
            sendKey(SDL_SCANCODE_P, true); // 长按不能恢复
            click(480, 425); // 暂停 -> 设置
            sendKey(SDL_SCANCODE_SPACE); // 设置内不能恢复游戏
            sendKey(SDL_SCANCODE_P);
            click(480, 448); // 暂停设置 -> 键位
            sendKey(SDL_SCANCODE_SPACE);
            sendKey(SDL_SCANCODE_P); // 键位界面也不能恢复游戏
            if (escapeBack) { sendKey(SDL_SCANCODE_ESCAPE); }
            else { click(48, 48); } // 键位 -> 设置
            if (escapeBack) { sendKey(SDL_SCANCODE_ESCAPE); }
            else { click(48, 48); }
            click(480, 370); // 返回暂停菜单后继续
            sendKey(SDL_SCANCODE_ESCAPE); // 再次暂停
            e.type = SDL_EVENT_QUIT;
            SDL_PushEvent(&e);
        });
        const int result = window.run();
        events.join();
        check(result == 0 && window.state() == zombie::GameState::Paused,
            "Settings must return to pause menu and preserve pause hotkeys");
    }
}

void testResultKeys() {
    using S = zombie::GameState;
    const std::array<S, 4> expected{S::Victory, S::Playing, S::Playing, S::Paused};
    for (int scenario = 0; scenario < 4; ++scenario) {
        zombie::Windows window;
        std::thread events([scenario] {
            SDL_Delay(200);
            SDL_Event e{};
            e.type = SDL_EVENT_WINDOW_FOCUS_GAINED;
            SDL_PushEvent(&e);
            auto key = [](SDL_Scancode code, bool repeat = false, SDL_Keymod mod = SDL_KMOD_NONE) {
                SDL_Event k{};
                k.type = SDL_EVENT_KEY_DOWN; k.key.scancode = code; k.key.repeat = repeat; k.key.mod = mod;
                SDL_PushEvent(&k);
            };
            key(SDL_SCANCODE_V); // 主菜单不能触发结算。
            key(SDL_SCANCODE_X);
            e.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
            e.button.button = SDL_BUTTON_LEFT; e.button.x = 480; e.button.y = 380;
            SDL_PushEvent(&e);
            e.type = SDL_EVENT_MOUSE_BUTTON_UP;
            SDL_PushEvent(&e);
            if (scenario == 1) {
                // 超范围种子应留在配置页；全选替换、退格后以 42 开局。
                e.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
                e.button.x = 480; e.button.y = 434;
                SDL_PushEvent(&e);
                e.type = SDL_EVENT_MOUSE_BUTTON_UP;
                SDL_PushEvent(&e);
                SDL_Event input{};
                input.type = SDL_EVENT_TEXT_INPUT;
                input.text.text = "4294967296";
                SDL_PushEvent(&input);
                key(SDL_SCANCODE_RETURN);
                key(SDL_SCANCODE_V);
                key(SDL_SCANCODE_A, false, SDL_KMOD_CTRL);
                input.text.text = "420";
                SDL_PushEvent(&input);
                key(SDL_SCANCODE_BACKSPACE);
            }
            key(SDL_SCANCODE_RETURN);
            if (scenario == 3) { key(SDL_SCANCODE_P); }
            if (scenario == 0) { key(SDL_SCANCODE_V); key(SDL_SCANCODE_X); }
            else if (scenario == 1) { key(SDL_SCANCODE_X); } // 实战失败由血量触发。
            else { key(SDL_SCANCODE_V, scenario == 2); key(SDL_SCANCODE_X, scenario == 2); }
            e.type = SDL_EVENT_QUIT;
            SDL_PushEvent(&e);
        });
        const int result = window.run();
        events.join();
        check(result == 0 && window.state() == expected[scenario], "Result key state and repeat guards");
    }
}

void testSettings() {
    const auto path = std::filesystem::current_path() / "test-display-settings.ini";
    std::filesystem::remove(path);
    zombie::Settings settings;
    settings.loadDisplay(path);
    check(!settings.fullscreen, "Default display settings");
    settings.fullscreen = true;
    check(settings.saveDisplay(path), "Save fullscreen");
    zombie::Settings reopened;
    reopened.loadDisplay(path);
    check(reopened.fullscreen, "Restore fullscreen on reopen");
    reopened.fullscreen = false;
    check(reopened.saveDisplay(path), "Save windowed");
    settings.loadDisplay(path);
    check(!settings.fullscreen, "Restore windowed on reopen");
    { std::ofstream file(path); file << "invalid"; }
    settings.fullscreen = true;
    settings.loadDisplay(path);
    check(!settings.fullscreen, "Invalid settings fallback");
    check(!settings.saveDisplay(path / "missing"), "Save failure reported");
    std::filesystem::remove(path);
    for (int target : {50, 100, 200}) {
        zombie::GameFlow flow;
        check(!flow.startGame(75), "Reject invalid zombie count");
        check(flow.startGame(target) && flow.zombieTarget() == target, "Session uses selected count");
    }
}

void testGameFlow() {
    zombie::GameFlow flow;
    using S = zombie::GameState;
    check(flow.state() == S::MainMenu && !flow.resume() && !flow.finishGame(true), "Initial state guards");
    check(flow.startGame() && flow.state() == S::Playing, "Start game");
    flow.update(1);
    check(flow.pause() && !flow.finishGame(false), "Pause transition");
    flow.update(10);
    check(flow.playTime() == 1, "Pause must freeze world time");
    check(flow.resume() && flow.finishGame(true) && flow.state() == S::Victory, "Victory transition");
    flow.update(10);
    check(!flow.resume() && !flow.pause() && flow.playTime() == 1, "Victory must stay frozen");
    check(flow.returnToMainMenu() && flow.startGame() && flow.playTime() == 0, "Fresh session");
    check(flow.finishGame(false) && flow.state() == S::Defeat && !flow.resume(), "Defeat transition");
    check(flow.returnToMainMenu(), "Return after defeat");
}

void testMenus() {
    check(SDL_Init(SDL_INIT_VIDEO) && TTF_Init(), SDL_GetError());
    {
        std::unique_ptr<SDL_Window, zombie::SdlDeleter> window(SDL_CreateWindow("menus", 960, 720, SDL_WINDOW_RESIZABLE));
        std::unique_ptr<SDL_Renderer, zombie::SdlDeleter> renderer(SDL_CreateRenderer(window.get(), nullptr));
        check(renderer != nullptr, SDL_GetError());
        zombie::fitViewport(renderer.get());
        SDL_SetRenderDrawBlendMode(renderer.get(), SDL_BLENDMODE_BLEND);
        zombie::Resources resources(renderer.get());
        zombie::GameGraphics graphics;
        graphics.load(resources);
        zombie::Menu menu;
        using S = zombie::GameState;
        using A = zombie::MenuAction;
        const std::array<S, 5> states{S::MainMenu, S::Playing, S::Paused, S::Victory, S::Defeat};
        const std::array<const char*, 5> names{"main-menu", "playing", "paused", "victory", "defeat"};
        for (size_t index = 0; index < states.size(); ++index) {
            menu.rebuild(states[index], resources, renderer.get());
            SDL_SetRenderDrawColor(renderer.get(), 24, 28, 34, 255);
            SDL_RenderClear(renderer.get());
            for (int y = 0; y < 720; y += 64) {
                for (int x = 0; x < 960; x += 64) {
                    graphics.sprite(zombie::SpriteId::ground).draw(renderer.get(),
                        {static_cast<float>(x), static_cast<float>(y), 64, 64});
                }
            }
            menu.draw(renderer.get());
            if (const char* output = SDL_getenv("ZOMBIE_UI_SNAPSHOTS")) {
                std::filesystem::create_directories(output);
                std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> snapshot(
                    SDL_RenderReadPixels(renderer.get(), nullptr), SDL_DestroySurface);
                check(snapshot != nullptr, SDL_GetError());
                check(IMG_SavePNG(snapshot.get(), (std::filesystem::u8path(output) /
                    (std::string(names[index]) + ".png")).u8string().c_str()), SDL_GetError());
            }
            SDL_Event event{};
            event.type = SDL_EVENT_KEY_DOWN;
            event.key.scancode = SDL_SCANCODE_RETURN;
            const A first = states[index] == S::MainMenu ? A::Setup : states[index] == S::Playing ? A::None :
                states[index] == S::Paused ? A::Resume : A::MainMenu;
            check(menu.handleEvent(event) == A::None, "Keyboard confirmation removed");
            for (auto key : {SDL_SCANCODE_W, SDL_SCANCODE_S, SDL_SCANCODE_UP, SDL_SCANCODE_DOWN}) {
                event.key.scancode = key;
                check(menu.handleEvent(event) == A::None, "Keyboard navigation removed");
            }
            event.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
            event.button.button = SDL_BUTTON_LEFT;
            event.button.x = 480; event.button.y = 380;
            menu.handleEvent(event);
            event.type = SDL_EVENT_MOUSE_BUTTON_UP;
            check(menu.handleEvent(event) == first, "Menu first mouse action");
            event = {};
            event.type = SDL_EVENT_KEY_DOWN;
            event.key.scancode = SDL_SCANCODE_RETURN;
            event.key.repeat = true;
            check(menu.handleEvent(event) == A::None, "Repeated confirmation");
        }
        menu.rebuild(S::MainMenu, resources, renderer.get());
        SDL_Event event{};
        event.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
        event.button.button = SDL_BUTTON_LEFT;
        event.button.x = 480; event.button.y = 380;
        check(menu.handleEvent(event) == A::None, "Mouse down should not activate");
        event.type = SDL_EVENT_WINDOW_FOCUS_LOST;
        menu.handleEvent(event);
        event.type = SDL_EVENT_MOUSE_BUTTON_UP;
        check(menu.handleEvent(event) == A::None, "Focus loss cancels click");
        event.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
        menu.handleEvent(event);
        event.type = SDL_EVENT_MOUSE_BUTTON_UP;
        check(menu.handleEvent(event) == A::Setup, "Start opens round setup");
        auto click = [&](float x, float y) {
            SDL_Event e{};
            e.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
            e.button.button = SDL_BUTTON_LEFT;
            e.button.x = x; e.button.y = y;
            menu.handleEvent(e);
            e.type = SDL_EVENT_MOUSE_BUTTON_UP;
            return menu.handleEvent(e);
        };
        check(click(480, 450) == A::Settings, "Main menu settings entry");
        check(click(480, 520) == A::Quit, "Main menu quit");
        zombie::Settings settings;
        zombie::RoundSetup setup;
        setup.zombieCount = 100;
        using Page = zombie::MenuPage;
        menu.rebuild(S::MainMenu, resources, renderer.get(), settings, Page::Setup, "", setup);
        check(click(350, 330) == A::Zombies50 && click(475, 330) == A::Zombies100 &&
            click(600, 330) == A::Zombies200, "Round setup uses the same three radio options");
        check(click(480, 434) == A::SeedInput && click(480, 542) == A::Start && click(48, 48) == A::Back,
            "Round setup provides seed editing, confirmation and back actions");
        menu.rebuild(S::MainMenu, resources, renderer.get(), settings, Page::Settings);
        SDL_RenderClear(renderer.get());
        menu.draw(renderer.get());
        if (const char* output = SDL_getenv("ZOMBIE_UI_SNAPSHOTS")) {
            std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> snapshot(
                SDL_RenderReadPixels(renderer.get(), nullptr), SDL_DestroySurface);
            check(snapshot && IMG_SavePNG(snapshot.get(), (std::filesystem::u8path(output) / "settings.png").u8string().c_str()), SDL_GetError());
        }
        check(click(380, 376) == A::Windowed && click(570, 376) == A::Fullscreen && click(480, 448) == A::Controls,
            "Settings contains display and controls actions");
        check(click(48, 48) == A::Back && click(250, 650) == A::None, "Settings return and outside click");
        menu.rebuild(S::Paused, resources, renderer.get(), settings);
        check(click(480, 425) == A::Settings, "Pause menu settings entry");
        check(click(480, 485) == A::MainMenu && click(480, 545) == A::Quit, "Pause menu remaining buttons");
        menu.rebuild(S::Paused, resources, renderer.get(), settings, Page::Settings);
        check(click(350, 330) == A::None && click(475, 330) == A::None &&
            click(600, 330) == A::None, "Paused settings does not have zombie choices");
        check(click(380, 376) == A::Windowed && click(570, 376) == A::Fullscreen,
            "Paused display choices remain enabled");
        check(click(48, 48) == A::Back, "Paused settings return");
        SDL_RenderClear(renderer.get());
        menu.draw(renderer.get());
        if (const char* output = SDL_getenv("ZOMBIE_UI_SNAPSHOTS")) {
            std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> snapshot(
                SDL_RenderReadPixels(renderer.get(), nullptr), SDL_DestroySurface);
            check(snapshot && IMG_SavePNG(snapshot.get(), (std::filesystem::u8path(output) / "paused-settings.png").u8string().c_str()), SDL_GetError());
        }
        for (S origin : {S::MainMenu, S::Paused}) {
            menu.rebuild(origin, resources, renderer.get(), settings, Page::Settings);
            check(click(480, 448) == A::Controls, "Settings controls entry");
            menu.rebuild(origin, resources, renderer.get(), settings, Page::Controls);
            check(click(48, 48) == A::Back, "Controls back icon");
            check(click(480, 570) == A::None, "Old bottom return button removed");
            check(click(350, 385) == A::None && click(570, 485) == A::None,
                "Controls page must not expose settings actions");
            SDL_RenderClear(renderer.get());
            menu.draw(renderer.get());
            if (const char* output = SDL_getenv("ZOMBIE_UI_SNAPSHOTS")) {
                std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> snapshot(
                    SDL_RenderReadPixels(renderer.get(), nullptr), SDL_DestroySurface);
                check(snapshot && IMG_SavePNG(snapshot.get(), (std::filesystem::u8path(output) /
                    (origin == S::Paused ? "paused-controls.png" : "controls.png")).u8string().c_str()), SDL_GetError());
            }
        }
        if (std::string(SDL_GetCurrentVideoDriver()) != "dummy") {
            check(SDL_SetWindowFullscreen(window.get(), true) && SDL_SyncWindow(window.get()), "Enter fullscreen");
            check((SDL_GetWindowFlags(window.get()) & SDL_WINDOW_FULLSCREEN) != 0, "Fullscreen flag");
            zombie::fitViewport(renderer.get());
            float x = 0, y = 0;
            check(SDL_RenderCoordinatesToWindow(renderer.get(), 480, 485, &x, &y), "Fullscreen coordinate mapping");
            SDL_Event mapped{};
            mapped.type = SDL_EVENT_MOUSE_BUTTON_UP;
            mapped.button.windowID = SDL_GetWindowID(window.get());
            mapped.button.x = x; mapped.button.y = y;
            check(SDL_ConvertEventToRenderCoordinates(renderer.get(), &mapped), "Fullscreen input mapping");
            check(std::abs(mapped.button.x - 480) < 1 && std::abs(mapped.button.y - 485) < 1, "Fullscreen click position");
            check(SDL_SetWindowFullscreen(window.get(), false) && SDL_SyncWindow(window.get()), "Leave fullscreen");
            check((SDL_GetWindowFlags(window.get()) & SDL_WINDOW_FULLSCREEN) == 0, "Windowed flag");
        }
        // 宽屏和窄屏均覆盖全部像素，鼠标映射到同一逻辑按钮。
        for (const auto size : {std::pair<int, int>{1280, 720}, {1920, 1080}, {720, 960}}) {
            check(SDL_SetWindowSize(window.get(), size.first, size.second), SDL_GetError());
            SDL_SyncWindow(window.get());
            SDL_PumpEvents();
            const auto layout = zombie::fitViewport(renderer.get());
            menu.setSize(layout.width, layout.height);
            menu.rebuild(S::MainMenu, resources, renderer.get());
            float scaleX = 0, scaleY = 0;
            check(SDL_GetRenderScale(renderer.get(), &scaleX, &scaleY) && std::abs(scaleX - scaleY) < 1e-6,
                "Text and buttons must keep uniform proportions");
            const float targetX = 350 + (layout.width - 960) / 2;
            const float targetY = 380 + (layout.height - 720) / 2;
            event.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
            event.button.windowID = SDL_GetWindowID(window.get());
            event.button.x = targetX * scaleX;
            event.button.y = targetY * scaleY;
            check(SDL_ConvertEventToRenderCoordinates(renderer.get(), &event), SDL_GetError());
            check(std::abs(event.button.x - targetX) < 1 && std::abs(event.button.y - targetY) < 1,
                "Resized uniform mouse coordinates");
            menu.handleEvent(event);
            event.type = SDL_EVENT_MOUSE_BUTTON_UP;
            check(menu.handleEvent(event) == A::Setup, "Uniformly scaled button click");
            for (int page = 0; page < 7; ++page) {
                const S state = page == 1 ? S::Paused : page == 2 ? S::Victory :
                    page == 3 ? S::Defeat : S::MainMenu;
                const Page menuPage = page == 4 ? Page::Settings : page == 5 ? Page::Controls :
                    page == 6 ? Page::Setup : Page::Default;
                menu.rebuild(state, resources, renderer.get(), settings, menuPage, "", setup);
                const float offsetX = (layout.width - 960) / 2, offsetY = (layout.height - 720) / 2;
                if (menuPage == Page::Settings) {
                    check(click(480 + offsetX, 448 + offsetY) == A::Controls, "Resized settings controls button");
                } else if (menuPage == Page::Setup) {
                    check(click(480 + offsetX, 434 + offsetY) == A::SeedInput &&
                        click(480 + offsetX, 542 + offsetY) == A::Start, "Resized round setup field and button");
                }
                SDL_SetRenderDrawColor(renderer.get(), 255, 0, 255, 255);
                SDL_RenderClear(renderer.get());
                menu.draw(renderer.get());
                std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> snapshot(
                    SDL_RenderReadPixels(renderer.get(), nullptr), SDL_DestroySurface);
                check(snapshot != nullptr, SDL_GetError());
                for (const auto point : {SDL_Point{0, 0}, SDL_Point{snapshot->w - 1, 0},
                        SDL_Point{0, snapshot->h - 1}, SDL_Point{snapshot->w - 1, snapshot->h - 1}}) {
                    Uint8 r, g, b, alpha;
                    check(SDL_ReadSurfacePixel(snapshot.get(), point.x, point.y, &r, &g, &b, &alpha), SDL_GetError());
                    check(r == 19 && g == 29 && b == 31, "Menu must fill every corner without bars or scene bleed");
                }
                if (const char* output = SDL_getenv("ZOMBIE_UI_SNAPSHOTS")) {
                    const auto name = "filled-" + std::to_string(size.first) + "-" + std::to_string(page) + ".png";
                    check(IMG_SavePNG(snapshot.get(), (std::filesystem::u8path(output) / name).u8string().c_str()), SDL_GetError());
                }
            }
        }
    }
    TTF_Quit();
    SDL_Quit();
}

void testGraphics() {
    check(SDL_Init(SDL_INIT_VIDEO) && TTF_Init(), SDL_GetError());
    {
        std::unique_ptr<SDL_Window, zombie::SdlDeleter> window(SDL_CreateWindow("graphics", 64, 64, 0));
        std::unique_ptr<SDL_Renderer, zombie::SdlDeleter> renderer(SDL_CreateRenderer(window.get(), nullptr));
        check(renderer != nullptr, SDL_GetError());
        const auto root = std::filesystem::u8path(SDL_GetBasePath()) / "graphics-fixture";
        std::filesystem::create_directories(root / "images");
        zombie::Resources resources(renderer.get(), root);
        zombie::Resources bundledResources(renderer.get());
        constexpr const char* separateImages[] = {"images/player_parts.png", "images/zombie_torso.png"};
        for (const auto* path : separateImages) {
            std::filesystem::copy_file(bundledResources.root() / path, root / path,
                std::filesystem::copy_options::overwrite_existing);
        }
        auto saveAtlas = [&] {
            std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> surface(
                SDL_CreateSurface(160, 64, SDL_PIXELFORMAT_RGBA32), SDL_DestroySurface);
            check(surface != nullptr, SDL_GetError());
            SDL_FillSurfaceRect(surface.get(), nullptr, SDL_MapSurfaceRGB(surface.get(), 0, 255, 0));
            SDL_Rect left{0, 0, 16, 32}, right{16, 0, 16, 32};
            SDL_FillSurfaceRect(surface.get(), &left, SDL_MapSurfaceRGB(surface.get(), 255, 0, 0));
            SDL_FillSurfaceRect(surface.get(), &right, SDL_MapSurfaceRGB(surface.get(), 0, 0, 255));
            const SDL_Rect ground{96, 32, 32, 32}, wall{128, 32, 32, 32};
            SDL_FillSurfaceRect(surface.get(), &ground, SDL_MapSurfaceRGB(surface.get(), 32, 64, 32));
            SDL_FillSurfaceRect(surface.get(), &wall, SDL_MapSurfaceRGB(surface.get(), 92, 90, 88));
            check(IMG_SavePNG(surface.get(), (root / "images/atlas.png").u8string().c_str()), SDL_GetError());
        };
        auto pixel = [&](int x, int y, Uint8 red, Uint8 green, Uint8 blue) {
            SDL_Rect area{x, y, 1, 1};
            std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> surface(
                SDL_RenderReadPixels(renderer.get(), &area), SDL_DestroySurface);
            check(surface != nullptr, SDL_GetError());
            Uint8 r, g, b, a;
            check(SDL_ReadSurfacePixel(surface.get(), 0, 0, &r, &g, &b, &a), SDL_GetError());
            check(r == red && g == green && b == blue, "Unexpected rendered pixel");
        };
        saveAtlas();
        zombie::GameGraphics graphics;
        graphics.load(resources);
        const SDL_FRect destination{0, 0, 32, 32};
        graphics.sprite(zombie::actorSprite(zombie::ActorType::player, zombie::VisualState::normal))
            .draw(renderer.get(), destination, 90);
        pixel(16, 8, 255, 0, 0);
        pixel(16, 24, 0, 0, 255);
        graphics.sprite(zombie::actorSprite(zombie::ActorType::player, zombie::VisualState::hurt))
            .draw(renderer.get(), destination);
        pixel(16, 16, 0, 255, 0);
        check(graphics.sprite(zombie::actorSprite(zombie::ActorType::zombie, zombie::VisualState::dead))
            .source.y == 32, "Death state selects second row");
        zombie::Camera camera;
        const zombie::arena::Layout layout(42);
        camera.follow({zombie::arena::bounds.x, zombie::arena::bounds.y + 32}, 64, 64);
        check(SDL_SetRenderDrawColor(renderer.get(), 24, 28, 34, 255) && SDL_RenderClear(renderer.get()), SDL_GetError());
        graphics.drawArena(renderer.get(), camera, {64, 64}, layout);
        pixel(16, 32, 24, 28, 34);
        pixel(32, 32, 151, 142, 111);
        pixel(48, 32, 32, 64, 32);
        const auto& firstWall = layout.walls().front();
        camera.follow({firstWall.x, firstWall.y + 32}, 64, 64);
        graphics.drawArena(renderer.get(), camera, {64, 64}, layout);
        pixel(16, 32, 32, 64, 32);
        pixel(48, 32, 92, 90, 88);
        zombie::TextLabel label;
        auto* font = bundledResources.font("images/ui.ttf", 18);
        check(font == bundledResources.font("images/ui.ttf", 18), "Font cache");
        label.set(renderer.get(), font, "HP 100");
        check(label.width() > 0 && label.height() > 0, "Text texture dimensions");
        label.draw(renderer.get(), 0, 32);
        label.set(renderer.get(), font, "");
        check(label.width() == 0 && label.height() == 0, "Clear text");
        for (const auto* path : separateImages) { std::filesystem::remove(root / path); }
        std::filesystem::remove(root / "images/atlas.png");
        std::filesystem::remove(root / "images");
        std::filesystem::remove(root);
    }
    TTF_Quit();
    SDL_Quit();
}
}

int main() {
    try {
        testClock();
        testPauseClock();
        std::cout << "Clock passed" << std::endl;
        testActors();
        testZombieChase();
        testZombieWander();
        testZombieContact();
        testCamera();
        testPlayerControls();
        testArenaCollision();
        testArenaSeeds();
        for (const std::uint32_t seed : {0u, 42u, 43u, std::numeric_limits<std::uint32_t>::max()}) {
            testArenaConnectivity(zombie::arena::Layout(seed));
        }
        testMovementIndependentOfAim();
        testWeaponModel();
        testActorDrawing();
        testInput();
        std::cout << "Input passed" << std::endl;
        testResources();
        std::cout << "Resources passed" << std::endl;
        testGraphics();
        std::cout << "Graphics passed" << std::endl;
        testSettings();
        testGameFlow();
        testMenus();
        std::cout << "Game flow and menus passed" << std::endl;
        testPauseSettingsFlow();
        testResultKeys();
        testLifecycle();
        std::cout << "Runtime foundation checks passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
