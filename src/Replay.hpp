#pragma once

#include <Geode/Geode.hpp>
#include <string>
#include <vector>

namespace RubyReplay {

struct Event {
    int tick = 0;
    int button = 1;
    bool down = false;
    bool p2 = false;
};

void onLevelInit(PlayLayer* pl);
void onLevelReset(PlayLayer* pl);
void onLevelComplete(PlayLayer* pl);
void onLevelQuit(PlayLayer* pl);
void beforeUpdate(GJBaseGameLayer* layer);
void afterUpdate(GJBaseGameLayer* layer);
bool handleButton(GJBaseGameLayer* layer, bool down, int button, bool isPlayer1);

void startRecording();
void stopRecording(bool autoSave = true);
void startPlayback();
void playFromStart();
void stopPlayback();
void stopAll();
void clear();

void toggleRecording();
void togglePlayback();

void saveSlot(int slot);
bool loadSlot(int slot);
void deleteSlot(int slot);
bool slotUsed(int slot);

bool isRecording();
bool isPlaying();
bool hasEvents();
int eventCount();
int currentTick();
int playhead();
std::string statusText();
std::string badgeText();
std::string summary();

} // namespace RubyReplay
