#pragma once

#include "zombie/resources.h"
#include "zombie/item.h"
#include <array>

namespace zombie {

class Camera;
class Player;
class Zombie;
struct ShotEffect;
namespace arena { class Layout; }

enum class SpriteId { player, playerHurt, playerDead, zombie, zombieHurt, zombieDead,
    ground, wall, count };
enum class ActorType { player, zombie };
enum class VisualState { normal, hurt, dead };
SpriteId actorSprite(ActorType actor, VisualState state);

struct Sprite {
    SDL_Texture* texture = nullptr; // 由 Resources 持有。
    SDL_FRect source{0, 0, 32, 32};
    void draw(SDL_Renderer* renderer, const SDL_FRect& destination, double angle = 0) const;
};

class TextLabel {
public:
    void set(SDL_Renderer* renderer, TTF_Font* font, const std::string& text,
        SDL_Color color = {235, 235, 235, 255});
    void draw(SDL_Renderer* renderer, float x, float y) const;
    float width() const { return width_; }
    float height() const { return height_; }

private:
    std::unique_ptr<SDL_Texture, SdlDeleter> texture_;
    std::string text_;
    TTF_Font* font_ = nullptr;
    SDL_Renderer* renderer_ = nullptr;
    SDL_Color color_{};
    float width_ = 0;
    float height_ = 0;
};

class GameGraphics {
public:
    void load(Resources& resources);
    const Sprite& sprite(SpriteId id) const { return sprites_.at(static_cast<size_t>(id)); }
    void drawArena(SDL_Renderer* renderer, const Camera& camera, SDL_FPoint viewSize, const arena::Layout& layout) const;
    void drawZombie(SDL_Renderer* renderer, const Camera& camera, const Zombie& zombie) const;
    void drawPlayer(SDL_Renderer* renderer, Resources& resources, const Camera& camera, const Player& player) const;
    void drawPlayerHealth(SDL_Renderer* renderer, Resources& resources, const Player& player);
    void drawPlayerAmmo(SDL_Renderer* renderer, Resources& resources, const Player& player);
    void drawKillCount(SDL_Renderer* renderer, Resources& resources, int kills, int target);
    void drawPausedStats(SDL_Renderer* renderer, Resources& resources, const Player& player,
        int kills, int target, SDL_FPoint viewSize);
    void drawItem(SDL_Renderer* renderer, const Camera& camera, const WorldItem& item) const;
    void drawNearbyItems(SDL_Renderer* renderer, Resources& resources, const ItemField& field,
        const std::vector<NearbyItem>& nearby, SDL_FPoint viewSize, SDL_FPoint mouse);
    void drawInventory(SDL_Renderer* renderer, const Inventory& inventory, SDL_FPoint viewSize, SDL_FPoint mouse) const;
    static std::optional<std::size_t> inventorySlotAt(SDL_FPoint viewSize, SDL_FPoint mouse);
    static std::optional<std::size_t> nearbyRowAt(SDL_FPoint viewSize, SDL_FPoint mouse, std::size_t count);
    void drawShot(SDL_Renderer* renderer, const Camera& camera, const ShotEffect& shot) const;

private:
    std::array<Sprite, static_cast<size_t>(SpriteId::count)> sprites_{};
    std::array<Sprite, static_cast<size_t>(ItemType::count)> itemSprites_{};
    Sprite playerTorso_;
    Sprite zombieTorso_;
    TextLabel playerHealth_;
    TextLabel playerAmmo_;
    TextLabel killCount_;
    TextLabel pausedStats_;
    TextLabel nearbyTitle_;
    std::vector<TextLabel> nearbyLabels_;
};

} // namespace zombie
