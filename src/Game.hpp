#pragma once

#include <Geode/Geode.hpp>
#include <string>
#include <string_view>

namespace RubyGame {

void init();

// Called from hooks.
float schedulerDelta(float dt);
float gameplayDelta(GJBaseGameLayer* layer, float dt);
void onPlayLayerInit(PlayLayer* pl);
void onPlayLayerPostUpdate(PlayLayer* pl, float dt);
void onBaseUpdateAfter(GJBaseGameLayer* layer);
bool interceptDestroyPlayer(PlayLayer* pl, PlayerObject* player, GameObject* object);
void afterDestroyPlayer(PlayLayer* pl, PlayerObject* player);
void onResetLevel(PlayLayer* pl);
void onLevelComplete(PlayLayer* pl);
void onQuit(PlayLayer* pl);
void onStartGame(PlayLayer* pl);
void onPracticeToggled(PlayLayer* pl, bool practiceMode);
bool interceptHandleButton(GJBaseGameLayer* layer, bool down, int button, bool isPlayer1);
void onConfigChanged();
void applyLevelSettings(PlayLayer* pl);

// Actions from the menu. Returns a short message for the toast.
bool runAction(std::string_view key, std::string& message);

// Read-only state for the HUD.
float getNoclipAccuracy();
int getNoclipDeaths();
int getNoclipTicks();
bool isNoclipActive();
float getNoclipFlash();
int getCps();
int getTotalClicks();
float getTpsEstimate();
double getSessionSeconds();
float getSpeedMultiplier();
int getTpsTarget();
bool isAutoClickHeld();
bool isForceKill();
float getVisualTime();

} // namespace RubyGame
