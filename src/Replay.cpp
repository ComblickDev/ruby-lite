#include "Replay.hpp"
#include "Config.hpp"

#include <Geode/binding/GJBaseGameLayer.hpp>
#include <Geode/binding/PlayLayer.hpp>
#include <Geode/binding/PlayerObject.hpp>

#include <algorithm>
#include <cstdlib>
#include <sstream>

using namespace geode::prelude;

namespace RubyReplay {

namespace {

std::vector<Event> g_events;
bool g_recording = false;
bool g_playing = false;
bool g_injecting = false;
bool g_resetForPlayback = false;
int g_recTick = 0;
int g_playTick = 0;
size_t g_playIdx = 0;
constexpr size_t kMaxEvents = 60000;

std::string slotKey(int slot) {
    return "replay.slot." + std::to_string(slot);
}

std::string encode(std::vector<Event> const& events) {
    std::string out = "RL1|";
    out.reserve(events.size() * 16 + 8);
    for (auto const& e : events) {
        out += std::to_string(e.tick);
        out += ',';
        out += std::to_string(e.button);
        out += ',';
        out += e.down ? '1' : '0';
        out += ',';
        out += e.p2 ? '1' : '0';
        out += ';';
    }
    return out;
}

std::vector<Event> decode(std::string const& data) {
    std::vector<Event> events;
    if (!data.starts_with("RL1|")) {
        return events;
    }
    size_t pos = 4;
    while (pos < data.size()) {
        size_t end = data.find(';', pos);
        if (end == std::string::npos) end = data.size();
        std::string item = data.substr(pos, end - pos);
        pos = end + 1;
        if (item.empty()) continue;
        std::vector<std::string> parts;
        std::stringstream ss(item);
        std::string part;
        while (std::getline(ss, part, ',')) {
            parts.push_back(part);
        }
        if (parts.size() != 4) continue;
        try {
            Event e;
            e.tick = std::stoi(parts[0]);
            e.button = std::stoi(parts[1]);
            e.down = parts[2] == "1";
            e.p2 = parts[3] == "1";
            events.push_back(e);
        }
        catch (...) {
            // Ignore a corrupted event and keep the rest.
        }
        if (events.size() >= kMaxEvents) break;
    }
    return events;
}

void injectButton(GJBaseGameLayer* layer, Event const& e) {
    if (!layer) return;
    g_injecting = true;
    layer->handleButton(e.down, e.button, !e.p2);
    g_injecting = false;
}

} // namespace

void onLevelInit(PlayLayer* pl) {
    (void)pl;
    g_recording = false;
    g_playing = false;
    g_resetForPlayback = false;
    g_recTick = 0;
    g_playTick = 0;
    g_playIdx = 0;

    if (Ruby::on("replay-auto-load")) {
        loadSlot(1);
    }

    if (Ruby::on("replay-auto-play") && !g_events.empty()) {
        startPlayback();
    }
    else if (Ruby::on("replay-auto-record")) {
        startRecording();
    }
}

void onLevelReset(PlayLayer* pl) {
    (void)pl;
    if (g_resetForPlayback) return;
    if (g_playing) {
        if (Ruby::on("replay-loop")) {
            g_playIdx = 0;
            g_playTick = 0;
        }
        else if (Ruby::on("replay-stop-on-death")) {
            stopPlayback();
        }
    }

    if (g_recording) {
        if (Ruby::on("replay-auto-save-death") && !g_events.empty()) {
            saveSlot(1);
        }
        if (Ruby::on("replay-auto-record")) {
            startRecording();
        }
        else {
            stopRecording(false);
        }
    }
}

void onLevelComplete(PlayLayer* pl) {
    (void)pl;
    if (g_playing) {
        g_playing = false;
    }
    if (g_recording) {
        stopRecording(true);
    }
}

void onLevelQuit(PlayLayer* pl) {
    (void)pl;
    if (g_playing) {
        g_playing = false;
    }
    if (g_recording) {
        stopRecording(true);
    }
}

void beforeUpdate(GJBaseGameLayer* layer) {
    if (!layer || layer != PlayLayer::get()) return;
    if (!g_playing) return;

    while (g_playIdx < g_events.size() && g_events[g_playIdx].tick <= g_playTick) {
        auto ev = g_events[g_playIdx++];
        injectButton(layer, ev);
    }
}

void afterUpdate(GJBaseGameLayer* layer) {
    if (!layer || layer != PlayLayer::get()) return;
    if (g_playing) {
        ++g_playTick;
    }
    if (g_recording) {
        ++g_recTick;
    }
}

bool handleButton(GJBaseGameLayer* layer, bool down, int button, bool isPlayer1) {
    if (g_injecting) return false;
    if (!layer || layer != PlayLayer::get()) return false;

    bool recordP2 = Ruby::on("replay-record-p2");
    if (g_playing && (isPlayer1 || recordP2)) {
        // The replay owns the inputs while it plays. The player's live input is ignored.
        return true;
    }

    if (g_recording && (isPlayer1 || recordP2) && g_events.size() < kMaxEvents) {
        Event e;
        e.tick = g_recTick;
        e.button = button;
        e.down = down;
        e.p2 = !isPlayer1;
        g_events.push_back(e);
    }
    return false;
}

void startRecording() {
    g_playing = false;
    g_recording = true;
    g_events.clear();
    g_recTick = 0;
    g_playTick = 0;
    g_playIdx = 0;
}

void stopRecording(bool autoSave) {
    if (!g_recording) return;
    g_recording = false;
    if (autoSave && Ruby::on("replay-auto-save") && !g_events.empty()) {
        saveSlot(1);
    }
}

void startPlayback() {
    if (g_events.empty()) return;
    if (g_recording) {
        stopRecording(false);
    }
    g_playing = true;
    g_playTick = 0;
    g_playIdx = 0;
}

void playFromStart() {
    if (g_events.empty()) return;
    auto* pl = PlayLayer::get();
    if (!pl) return;
    if (g_recording) {
        stopRecording(false);
    }
    g_playing = false;
    g_resetForPlayback = true;
    pl->resetLevelFromStart();
    g_resetForPlayback = false;
    startPlayback();
}

void stopPlayback() {
    g_playing = false;
}

void stopAll() {
    g_playing = false;
    if (g_recording) {
        stopRecording(true);
    }
}

void clear() {
    g_playing = false;
    g_recording = false;
    g_events.clear();
    g_playIdx = 0;
    g_playTick = 0;
    g_recTick = 0;
}

void toggleRecording() {
    if (g_recording) {
        stopRecording(true);
    }
    else {
        startRecording();
    }
}

void togglePlayback() {
    if (g_playing) {
        stopPlayback();
    }
    else {
        startPlayback();
    }
}

void saveSlot(int slot) {
    if (slot < 1 || slot > 3) return;
    Mod::get()->setSavedValue<std::string>(slotKey(slot), encode(g_events));
}

bool loadSlot(int slot) {
    if (slot < 1 || slot > 3) return false;
    auto data = Mod::get()->getSavedValue<std::string>(slotKey(slot), "");
    auto events = decode(data);
    if (events.empty()) return false;
    g_playing = false;
    g_recording = false;
    g_events = std::move(events);
    g_playIdx = 0;
    g_playTick = 0;
    g_recTick = 0;
    return true;
}

void deleteSlot(int slot) {
    if (slot < 1 || slot > 3) return;
    Mod::get()->setSavedValue<std::string>(slotKey(slot), "");
}

bool slotUsed(int slot) {
    if (slot < 1 || slot > 3) return false;
    return !Mod::get()->getSavedValue<std::string>(slotKey(slot), "").empty();
}

bool isRecording() { return g_recording; }
bool isPlaying() { return g_playing; }
bool hasEvents() { return !g_events.empty(); }
int eventCount() { return static_cast<int>(g_events.size()); }
int currentTick() { return g_playing ? g_playTick : g_recTick; }
int playhead() { return static_cast<int>(g_playIdx); }

std::string statusText() {
    if (g_recording) return "REC";
    if (g_playing) return "PLAY";
    return "IDLE";
}

std::string badgeText() {
    if (g_recording) {
        return "REC  " + std::to_string(g_recTick) + "  |  " + std::to_string(g_events.size()) + " events";
    }
    if (g_playing) {
        return "PLAY  " + std::to_string(g_playTick) + "  |  " + std::to_string(g_playIdx) + "/" +
               std::to_string(g_events.size());
    }
    return "REPLAY IDLE  |  " + std::to_string(g_events.size()) + " events";
}

std::string summary() {
    std::string s = "Ruby Lite Replay Summary\n";
    s += "State: " + statusText() + "\n";
    s += "Events: " + std::to_string(g_events.size()) + "\n";
    s += "Tick: " + std::to_string(currentTick()) + "\n";
    s += "Playhead: " + std::to_string(g_playIdx) + "\n";
    s += "Slot 1: " + std::string(slotUsed(1) ? "used" : "empty") + "\n";
    s += "Slot 2: " + std::string(slotUsed(2) ? "used" : "empty") + "\n";
    s += "Slot 3: " + std::string(slotUsed(3) ? "used" : "empty") + "\n";
    return s;
}

} // namespace RubyReplay
