#include "zombie/graphics.h"
#include "zombie/arena.h"
#include "zombie/camera.h"
#include "zombie/player.h"
#include "zombie/zombie.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace zombie {
namespace {
void require(bool ok, const char* operation) {
    if (!ok) { throw std::runtime_error(std::string(operation) + ": " + SDL_GetError()); }
}

void fill(SDL_Renderer* renderer, const SDL_FRect& area, SDL_Color color) {
    require(SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a) &&
        SDL_RenderFillRect(renderer, &area), "Colored rectangle");
}

Sprite loadSprite(Resources& resources, const std::string& path, SDL_FRect source = {}) {
    auto* texture = resources.texture(path);
    float width, height;
    require(SDL_GetTextureSize(texture, &width, &height), "Sprite texture size");
    require(SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST), "Sprite scale mode");
    if (source.w == 0 && source.h == 0) { source = {0, 0, width, height}; }
    if (source.x + source.w > width || source.y + source.h > height) {
        throw std::runtime_error("Sprite source exceeds image: " + path);
    }
    return {texture, source};
}

constexpr std::size_t inventoryColumns = 5;
constexpr float slotSize = 48, slotStride = 56;
constexpr float inventoryPadding = 16;
constexpr SDL_Color panelColor{17, 26, 28, 244};
constexpr SDL_Color accentColor{221, 201, 136, 255};

SDL_FRect inventoryPanel(SDL_FPoint view) {
    constexpr auto rows = (Inventory::capacity + inventoryColumns - 1) / inventoryColumns;
    constexpr float width = (inventoryColumns - 1) * slotStride + slotSize + inventoryPadding * 2;
    constexpr float height = (rows - 1) * slotStride + slotSize + inventoryPadding * 2;
    return {24, (view.y - height) / 2, width, height};
}

SDL_FRect inventorySlot(SDL_FRect panel, std::size_t index) {
    return {panel.x + inventoryPadding + static_cast<float>(index % inventoryColumns) * slotStride,
        panel.y + inventoryPadding + static_cast<float>(index / inventoryColumns) * slotStride, slotSize, slotSize};
}

SDL_FRect nearbyRow(SDL_FPoint view, std::size_t index) {
    return {view.x - 248, 183 + static_cast<float>(index) * 36, 208, 32};
}

std::string ammoText(const Player& player) {
    return std::to_string(player.gun().magazineAmmo()) + " / " + std::to_string(player.gun().reserveAmmo());
}

std::string killText(int kills, int target) {
    return "击杀 " + std::to_string(kills) + " / " + std::to_string(target);
}
}

SpriteId actorSprite(ActorType actor, VisualState state) {
    static constexpr SpriteId player[] = {SpriteId::player, SpriteId::playerHurt, SpriteId::playerDead};
    static constexpr SpriteId zombie[] = {SpriteId::zombie, SpriteId::zombieHurt, SpriteId::zombieDead};
    const auto index = static_cast<size_t>(state);
    if (index >= 3) { throw std::invalid_argument("Invalid visual state"); }
    return actor == ActorType::player ? player[index] : zombie[index];
}

void Sprite::draw(SDL_Renderer* renderer, const SDL_FRect& destination, double angle) const {
    if (!texture) { return; }
    if (!std::isfinite(angle)) { throw std::invalid_argument("Invalid sprite angle"); }
    // 角度以度计，绕目标矩形中心顺时针旋转。
    require(SDL_RenderTextureRotated(renderer, texture, &source, &destination,
        angle, nullptr, SDL_FLIP_NONE), "Draw sprite");
}

void TextLabel::set(SDL_Renderer* renderer, TTF_Font* font, const std::string& text, SDL_Color color) {
    if (renderer_ == renderer && font_ == font && text_ == text &&
        color_.r == color.r && color_.g == color.g && color_.b == color.b && color_.a == color.a) { return; }
    std::unique_ptr<SDL_Texture, SdlDeleter> next;
    float width = 0, height = 0;
    if (!text.empty()) {
        if (!font || !renderer) { throw std::invalid_argument("Text requires font and renderer"); }
        std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> surface(
            TTF_RenderText_Blended(font, text.c_str(), text.size(), color), SDL_DestroySurface);
        require(surface != nullptr, "Render UTF-8 text");
        next.reset(SDL_CreateTextureFromSurface(renderer, surface.get()));
        require(next != nullptr, "Create text texture");
        width = static_cast<float>(surface->w);
        height = static_cast<float>(surface->h);
    }
    texture_ = std::move(next);
    width_ = width;
    height_ = height;
    text_ = text;
    font_ = font;
    renderer_ = renderer;
    color_ = color;
}

void TextLabel::draw(SDL_Renderer* renderer, float x, float y) const {
    if (!texture_) { return; }
    const SDL_FRect destination{x, y, width_, height_};
    require(SDL_RenderTexture(renderer, texture_.get(), nullptr, &destination), "Draw text");
}

void GameGraphics::load(Resources& resources) {
    const auto atlas = loadSprite(resources, "images/atlas.png");
    if (atlas.source.w != 160 || atlas.source.h != 64) {
        throw std::runtime_error("images/atlas.png must be 160x64 (5 columns x 2 rows of 32x32)");
    }
    constexpr std::array<unsigned, static_cast<std::size_t>(SpriteId::count)> atlasCells{
        0, 1, 2, 3, 4, 5, 8, 9
    };
    for (std::size_t i = 0; i < atlasCells.size(); ++i) {
        const auto cell = atlasCells[i];
        sprites_[i] = {atlas.texture, {static_cast<float>((cell % 5) * 32),
            static_cast<float>((cell / 5) * 32), 32, 32}};
    }
    const std::array itemArt{
        std::pair{ItemType::ammo, SDL_FRect{32, 32, 32, 32}},
        std::pair{ItemType::health, SDL_FRect{64, 32, 32, 32}}
    };
    for (const auto& [type, source] : itemArt) {
        itemSprites_[static_cast<std::size_t>(type)] = loadSprite(resources, "images/atlas.png", source);
    }
    playerTorso_ = loadSprite(resources, "images/player_parts.png", {166, 172, 346, 303});
    zombieTorso_ = loadSprite(resources, "images/zombie_torso.png", {220, 280, 824, 704});
}

void GameGraphics::drawArena(SDL_Renderer* renderer, const Camera& camera, SDL_FPoint viewSize,
    const arena::Layout& layout) const {
    const auto origin = camera.position();
    const SDL_FRect view{origin.x, origin.y, viewSize.x, viewSize.y};
    auto drawTiles = [&](const SDL_FRect& area, SpriteId material) {
        if (!SDL_HasRectIntersectionFloat(&area, &view)) { return; }
        const auto& tile = sprite(material);
        for (float y = area.y; y < area.y + area.h; y += arena::tileSize) {
            for (float x = area.x; x < area.x + area.w; x += arena::tileSize) {
                const SDL_FRect bounds{x, y, arena::tileSize, arena::tileSize};
                if (SDL_HasRectIntersectionFloat(&bounds, &view)) {
                    tile.draw(renderer, camera.worldToScreen(bounds));
                }
            }
        }
    };
    drawTiles(arena::bounds, SpriteId::ground);

    // 用稀疏的地面标记提供世界坐标参照，标记随地面一起滚动。
    constexpr float markerSpacing = arena::tileSize * 4;
    require(SDL_SetRenderDrawColor(renderer, 188, 179, 145, 134), "Ground marker color");
    for (float y = 0; y < arena::bounds.y + arena::bounds.h; y += markerSpacing) {
        for (float x = 0; x < arena::bounds.x + arena::bounds.w; x += markerSpacing) {
            const auto marker = camera.worldToScreen({x - 5, y - 5, 10, 10});
            require(SDL_RenderLine(renderer, marker.x, marker.y + 5, marker.x + 10, marker.y + 5), "Ground marker");
            require(SDL_RenderLine(renderer, marker.x + 5, marker.y, marker.x + 5, marker.y + 10), "Ground marker");
        }
    }

    for (const auto& wall : layout.walls()) {
        drawTiles(wall, SpriteId::wall);
    }
    const auto edge = camera.worldToScreen(arena::bounds);
    require(SDL_SetRenderDrawColor(renderer, 151, 142, 111, 255), "Map edge color");
    require(SDL_RenderRect(renderer, &edge), "Map edge");
}

void GameGraphics::drawZombie(SDL_Renderer* renderer, const Camera& camera, const Zombie& zombie) const {
    const auto state = zombie.visualState();
    if (state != VisualState::normal) {
        const auto color = state == VisualState::hurt ? SDL_Color{255, 125, 125, 255} : SDL_Color{110, 110, 110, 255};
        require(SDL_SetTextureColorMod(zombieTorso_.texture, color.r, color.g, color.b), "Zombie state tint");
    }
    const auto center = zombie.position();
    constexpr float width = 30;
    const float height = width * zombieTorso_.source.h / zombieTorso_.source.w;
    const auto destination = camera.worldToScreen({center.x - width / 2, center.y - height / 2, width, height});
    zombieTorso_.draw(renderer, destination, zombie.facingAngle());
    if (state != VisualState::normal) {
        require(SDL_SetTextureColorMod(zombieTorso_.texture, 255, 255, 255), "Reset zombie tint");
    }
    if (zombie.health() > 0) {
        const auto bar = camera.worldToScreen({center.x - 14, center.y - 21, 28, 5});
        const float fraction = static_cast<float>(zombie.health()) / zombie.maxHealth();
        fill(renderer, bar, {31, 23, 25, 255});
        fill(renderer, {bar.x + 1, bar.y + 1, (bar.w - 2) * fraction, bar.h - 2}, {206, 65, 67, 255});
    }
}

void GameGraphics::drawPlayer(SDL_Renderer* renderer, Resources& resources,
    const Camera& camera, const Player& player) const {
    if (player.visualState() == VisualState::dead) {
        sprite(player.spriteId()).draw(renderer, camera.worldToScreen(player.collisionBounds()), player.facingAngle());
        return;
    }
    auto drawPart = [&](const Sprite& part, SDL_FPoint localCenter, SDL_FPoint size) {
        const auto center = player.localToWorld(localCenter);
        const auto destination = camera.worldToScreen({center.x - size.x / 2, center.y - size.y / 2, size.x, size.y});
        part.draw(renderer, destination, player.facingAngle());
    };
    const auto& model = player.weaponModel();
    const auto gun = loadSprite(resources, model.texturePath, model.source);
    drawPart(gun, {model.attachment.x + model.size.x / 2 - model.grip.x,
        model.attachment.y + model.size.y / 2 - model.grip.y}, model.size);
    const bool hurt = player.visualState() == VisualState::hurt;
    if (hurt) {
        require(SDL_SetTextureColorMod(playerTorso_.texture, 255, 112, 112), "Player hurt tint");
    }
    drawPart(playerTorso_, {-2, 0}, {30, 30 * playerTorso_.source.h / playerTorso_.source.w});
    if (hurt) {
        require(SDL_SetTextureColorMod(playerTorso_.texture, 255, 255, 255), "Reset player tint");
    }
}

void GameGraphics::drawPlayerHealth(SDL_Renderer* renderer, Resources& resources, const Player& player) {
    constexpr SDL_FRect bar{24, 24, 196, 28};
    constexpr float inset = 2;
    const SDL_FRect track{bar.x + inset, bar.y + inset, bar.w - inset * 2, bar.h - inset * 2};
    fill(renderer, bar, {133, 102, 101, 255});
    fill(renderer, track, {47, 24, 27, 255});
    if (player.health() > 0) {
        const float fraction = static_cast<float>(player.health()) / player.maxHealth();
        fill(renderer, {track.x, track.y, track.w * fraction, track.h}, {167, 47, 53, 255});
    }
    playerHealth_.set(renderer, resources.font("images/ui.ttf", 18),
        std::to_string(player.health()) + "/" + std::to_string(player.maxHealth()), {255, 246, 242, 255});
    playerHealth_.draw(renderer, bar.x + (bar.w - playerHealth_.width()) / 2,
        bar.y + (bar.h - playerHealth_.height()) / 2);
}

void GameGraphics::drawPlayerAmmo(SDL_Renderer* renderer, Resources& resources, const Player& player) {
    const auto& gun = player.gun();
    auto text = ammoText(player);
    if (player.ammo() == 0) { text += "  弹药耗尽"; }
    const SDL_Color color = gun.reloading() ? SDL_Color{238, 183, 92, 255} : SDL_Color{245, 230, 200, 255};
    playerAmmo_.set(renderer, resources.font("images/ui.ttf", 18), text, color);
    const SDL_FRect icon{26, 64, 20, 20};
    itemSprites_[static_cast<std::size_t>(ItemType::ammo)].draw(renderer, icon);
    playerAmmo_.draw(renderer, 52, icon.y + (icon.h - playerAmmo_.height()) / 2);
}

void GameGraphics::drawKillCount(SDL_Renderer* renderer, Resources& resources, int kills, int target) {
    killCount_.set(renderer, resources.font("images/ui.ttf", 18), killText(kills, target));
    killCount_.draw(renderer, 24, 94);
}

void GameGraphics::drawPausedStats(SDL_Renderer* renderer, Resources& resources, const Player& player,
    int kills, int target, SDL_FPoint viewSize) {
    pausedStats_.set(renderer, resources.font("images/ui.ttf", 16),
        "血量 " + std::to_string(player.health()) + "/" + std::to_string(player.maxHealth()) +
        "     弹匣 / 备弹 " + ammoText(player) + "     " + killText(kills, target), accentColor);
    pausedStats_.draw(renderer, (viewSize.x - pausedStats_.width()) / 2, viewSize.y / 2 - 36);
}

void GameGraphics::drawItem(SDL_Renderer* renderer, const Camera& camera, const WorldItem& item) const {
    const auto rect = camera.worldToScreen(item.bounds());
    fill(renderer, rect, {16, 24, 27, 210});
    itemSprites_.at(static_cast<std::size_t>(item.type)).draw(renderer, rect);
}

std::optional<std::size_t> GameGraphics::inventorySlotAt(SDL_FPoint viewSize, SDL_FPoint mouse) {
    const auto panel = inventoryPanel(viewSize);
    for (std::size_t i = 0; i < Inventory::capacity; ++i) {
        const auto rect = inventorySlot(panel, i);
        if (SDL_PointInRectFloat(&mouse, &rect)) { return i; }
    }
    return std::nullopt;
}

std::optional<std::size_t> GameGraphics::nearbyRowAt(SDL_FPoint viewSize, SDL_FPoint mouse, std::size_t count) {
    for (std::size_t i = 0; i < count; ++i) {
        const auto rect = nearbyRow(viewSize, i);
        if (SDL_PointInRectFloat(&mouse, &rect)) { return i; }
    }
    return std::nullopt;
}

void GameGraphics::drawNearbyItems(SDL_Renderer* renderer, Resources& resources, const ItemField& field,
    const std::vector<NearbyItem>& nearby, SDL_FPoint viewSize, SDL_FPoint mouse) {
    if (nearby.empty()) { return; }
    auto* font = resources.font("images/ui.ttf", 16);
    const auto first = nearbyRow(viewSize, 0);
    const auto last = nearbyRow(viewSize, nearby.size() - 1);
    fill(renderer, {first.x - 12, first.y - 39, first.w + 24, last.y + last.h - first.y + 51}, panelColor);
    nearbyTitle_.set(renderer, font, "附近物品", accentColor);
    nearbyTitle_.draw(renderer, first.x, first.y - 30);
    const auto hovered = nearbyRowAt(viewSize, mouse, nearby.size());
    nearbyLabels_.resize(nearby.size());
    for (std::size_t i = 0; i < nearby.size(); ++i) {
        const auto& entry = nearby[i];
        const auto& item = field.items()[entry.index];
        const auto row = nearbyRow(viewSize, i);
        fill(renderer, row, hovered == i ? SDL_Color{64, 78, 70, 255} : SDL_Color{32, 44, 45, 255});
        itemSprites_.at(static_cast<std::size_t>(item.type)).draw(renderer, {row.x + 5, row.y + 4, 24, 24});
        auto& label = nearbyLabels_[i];
        label.set(renderer, font, itemName(item.type));
        label.draw(renderer, row.x + 38, row.y + (row.h - label.height()) / 2);
    }
}

void GameGraphics::drawInventory(SDL_Renderer* renderer, const Inventory& inventory,
    SDL_FPoint viewSize, SDL_FPoint mouse) const {
    const auto panel = inventoryPanel(viewSize);
    const auto hovered = inventorySlotAt(viewSize, mouse);
    fill(renderer, panel, panelColor);
    const auto& slots = inventory.slots();
    for (std::size_t i = 0; i < slots.size(); ++i) {
        const auto rect = inventorySlot(panel, i);
        fill(renderer, rect, hovered == i ? accentColor : SDL_Color{72, 89, 84, 255});
        fill(renderer, {rect.x + 1, rect.y + 1, rect.w - 2, rect.h - 2}, {33, 47, 47, 255});
        if (slots[i]) {
            itemSprites_.at(static_cast<std::size_t>(*slots[i])).draw(renderer, {rect.x + 8, rect.y + 8, 32, 32});
        }
    }
}

void GameGraphics::drawShot(SDL_Renderer* renderer, const Camera& camera, const ShotEffect& shot) const {
    if (shot.remaining <= 0) { return; }
    const float age = static_cast<float>(std::max(0.0, ShotEffect::duration - shot.remaining));
    const auto eye = camera.position();
    const SDL_FPoint from{shot.muzzle.x - eye.x, shot.muzzle.y - eye.y};
    const SDL_FPoint to{shot.end.x - eye.x, shot.end.y - eye.y};
    const SDL_FPoint delta{to.x - from.x, to.y - from.y};
    const float distance = std::hypot(delta.x, delta.y);
    const SDL_FPoint direction = distance > 0 ? SDL_FPoint{delta.x / distance, delta.y / distance} : SDL_FPoint{1, 0};
    const float flightTime = std::min(distance / 4200.0f, 0.075f);
    auto line = [&](SDL_FPoint start, SDL_FPoint end, SDL_Color color) {
        require(SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a) &&
            SDL_RenderLine(renderer, start.x, start.y, end.x, end.y), "Shot effect line");
    };

    // 命中已经结算。只在渲染层沿原射线移动短弹痕，长度与射程无关。
    if (age < flightTime) {
        auto along = [&](float offset) {
            return SDL_FPoint{from.x + direction.x * offset, from.y + direction.y * offset};
        };
        const float progress = age / flightTime;
        const float head = distance * progress;
        const float core = std::max(0.0f, head - 3);
        const float tail = std::max(0.0f, head - 13);
        const float fade = 1 - 0.5f * progress;
        line(along(tail), along(core), {213, 155, 94, static_cast<Uint8>(112 * fade)});
        line(along(core), along(head), {255, 232, 178, static_cast<Uint8>(230 * fade)});
    }

    constexpr float muzzleFlashTime = 0.028f;
    if (age < muzzleFlashTime) {
        const float fade = 1 - age / muzzleFlashTime;
        const auto alpha = static_cast<Uint8>(fade * 255);
        const float forward = std::min(5.0f * fade, distance);
        const SDL_FPoint tip{from.x + direction.x * forward, from.y + direction.y * forward};
        const SDL_FPoint side{-direction.y * fade * 3, direction.x * fade * 3};
        line(from, {tip.x + side.x, tip.y + side.y}, {249, 164, 77, alpha});
        line(from, {tip.x - side.x, tip.y - side.y}, {249, 164, 77, alpha});
        fill(renderer, {from.x - 1, from.y - 1, 2, 2}, {255, 238, 191, alpha});
    }

    constexpr float impactFlashTime = 0.045f;
    const float impactAge = age - flightTime;
    if (shot.impact != ShotImpact::none && impactAge >= 0 && impactAge < impactFlashTime) {
        const float progress = impactAge / impactFlashTime;
        const auto alpha = static_cast<Uint8>((1 - progress) * 230);
        const auto color = shot.impact == ShotImpact::zombie ? SDL_Color{223, 94, 65, alpha}
            : SDL_Color{242, 191, 123, alpha};
        fill(renderer, {to.x - 1, to.y - 1, 2, 2}, color);
        const float spread = 2 + 4 * progress;
        const SDL_FPoint recoil{to.x - direction.x * spread, to.y - direction.y * spread};
        fill(renderer, {recoil.x - direction.y * spread, recoil.y + direction.x * spread, 1.5f, 1.5f}, color);
        fill(renderer, {recoil.x + direction.y * spread, recoil.y - direction.x * spread, 1.5f, 1.5f}, color);
    }
}

} // namespace zombie
