#include "zombie/graphics.h"
#include "zombie/arena.h"
#include "zombie/camera.h"
#include "zombie/player.h"
#include "zombie/zombie.h"
#include <cmath>
#include <stdexcept>

namespace zombie {
namespace {
void require(bool ok, const char* operation) {
    if (!ok) { throw std::runtime_error(std::string(operation) + ": " + SDL_GetError()); }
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
    for (size_t i = 0; i < sprites_.size(); ++i) {
        sprites_[i] = {atlas.texture, {static_cast<float>((i % 5) * 32), static_cast<float>((i / 5) * 32), 32, 32}};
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
    auto fillBar = [&](const SDL_FRect& area, SDL_Color color) {
        require(SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a) &&
            SDL_RenderFillRect(renderer, &area), "Player health bar");
    };
    fillBar(bar, {133, 102, 101, 255});
    fillBar(track, {47, 24, 27, 255});
    if (player.health() > 0) {
        const float fraction = static_cast<float>(player.health()) / player.maxHealth();
        fillBar({track.x, track.y, track.w * fraction, track.h}, {167, 47, 53, 255});
    }
    playerHealth_.set(renderer, resources.font("images/ui.ttf", 18),
        std::to_string(player.health()) + "/" + std::to_string(player.maxHealth()), {255, 246, 242, 255});
    playerHealth_.draw(renderer, bar.x + (bar.w - playerHealth_.width()) / 2,
        bar.y + (bar.h - playerHealth_.height()) / 2);
}

} // namespace zombie
