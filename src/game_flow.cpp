#include "zombie/game_flow.h"

namespace zombie {
void GameFlow::enter(GameState state) { state_ = state; ++revision_; }

bool GameFlow::startGame(int zombieCount) {
    if (state_ != GameState::MainMenu) { return false; }
    if (zombieCount != 50 && zombieCount != 100 && zombieCount != 200) { return false; }
    zombieTarget_ = zombieCount;
    playTime_ = 0;
    enter(GameState::Playing);
    return true;
}
bool GameFlow::pause() {
    if (state_ != GameState::Playing) { return false; }
    enter(GameState::Paused);
    return true;
}
bool GameFlow::resume() {
    if (state_ != GameState::Paused) { return false; }
    enter(GameState::Playing);
    return true;
}
bool GameFlow::resolveRound(int playerHealth, int spawnedCount, bool zombiesRemain) {
    if (state_ != GameState::Playing) { return false; }
    if (playerHealth <= 0) {
        enter(GameState::Defeat);
    } else if (spawnedCount >= zombieTarget_ && !zombiesRemain) {
        enter(GameState::Victory);
    } else {
        return false;
    }
    return true;
}
bool GameFlow::returnToMainMenu() {
    if (state_ == GameState::MainMenu || state_ == GameState::Playing) { return false; }
    enter(GameState::MainMenu);
    return true;
}
void GameFlow::update(double deltaTime) {
    if (state_ == GameState::Playing && deltaTime > 0) { playTime_ += deltaTime; }
}
} // namespace zombie
