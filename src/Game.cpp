#include "Game.hpp"
#include "Config.hpp"
#include "Replay.hpp"

#include <Geode/binding/GJBaseGameLayer.hpp>
#include <Geode/binding/GJGameLevel.hpp>
#include <Geode/binding/GameManager.hpp>
#include <Geode/binding/PlayLayer.hpp>
#include <Geode/binding/PlayerObject.hpp>
#include <Geode/utils/general.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <deque>
#include <random>

using namespace geode::prelude;

namespace RubyGame {

namespace {

struct SavedColors {
    cocos2d::ccColor3B p1c1{255, 255, 255};
    cocos2d::ccColor3B p1c2{255, 255, 255};
    cocos2d::ccColor3B p2c1{255, 255, 255};
    cocos2d::ccColor3B p2c2{255, 255, 255};
};

struct Runtime {
    PlayLayer* pl = nullptr;
    double sessionStart = 0.0;
    double sessionTimer = 0.0;

    int noclipTicks = 0;
    int noclipBypassed = 0;
    float flashTimer = 0.0f;
    bool noclipWasActive = false;
    bool debugDrawOn = false;
    bool progressHidden = false;
    bool infoHidden = false;

    float autoClickTimer = 0.0f;
    float autoClickRelease = 0.0f;
    bool autoClickHeld = false;
    float checkpointTimer = 0.0f;
    float restartTimer = -1.0f;
    bool forceKill = false;

    bool hiddenP1 = false;
    bool hiddenP2 = false;
    bool scaleOverridden1 = false;
    bool scaleOverridden2 = false;
    bool opacityOverridden1 = false;
    bool opacityOverridden2 = false;
    bool colorOverridden1 = false;
    bool colorOverridden2 = false;
    bool randomColorsValid = false;
    cocos2d::ccColor3B randomC1{220, 30, 50};
    cocos2d::ccColor3B randomC2{255, 120, 140};
    bool forceRandom = false;
    SavedColors saved;

    float visualTime = 0.0f;
    float tpsEstimate = 60.0f;
    int tpsCounter = 0;
    std::chrono::steady_clock::time_point tpsLast{};

    int totalClicks = 0;
    std::deque<std::chrono::steady_clock::time_point> clickTimes;
    bool autoClickWasActive = false;
};

Runtime g;

std::mt19937& rng() {
    static std::mt19937 engine(static_cast<uint32_t>(
        std::chrono::high_resolution_clock::now().time_since_epoch().count()));
    return engine;
}

int randInt(int lo, int hi) {
    std::uniform_int_distribution<int> dist(lo, hi);
    return dist(rng());
}

cocos2d::ccColor3B hsvToRgb(float h, float s, float v) {
    h = h - std::floor(h);
    float hh = h * 6.0f;
    int i = static_cast<int>(std::floor(hh));
    float f = hh - i;
    float p = v * (1.0f - s);
    float q = v * (1.0f - s * f);
    float t = v * (1.0f - s * (1.0f - f));
    float r = 0, gch = 0, b = 0;
    switch (i % 6) {
        case 0: r = v; gch = t; b = p; break;
        case 1: r = q; gch = v; b = p; break;
        case 2: r = p; gch = v; b = t; break;
        case 3: r = p; gch = q; b = v; break;
        case 4: r = t; gch = p; b = v; break;
        default: r = v; gch = p; b = q; break;
    }
    return cocos2d::ccColor3B{
        static_cast<GLubyte>(std::clamp(r, 0.0f, 1.0f) * 255.0f),
        static_cast<GLubyte>(std::clamp(gch, 0.0f, 1.0f) * 255.0f),
        static_cast<GLubyte>(std::clamp(b, 0.0f, 1.0f) * 255.0f),
    };
}

float speedValue() {
    static constexpr float values[] = {0.25f, 0.5f, 0.75f, 1.0f, 1.25f, 1.5f, 1.75f, 2.0f, 2.5f, 3.0f, 4.0f};
    return values[std::clamp(Ruby::choice("speedhack"), 0, 10)];
}

float tpsValue() {
    static constexpr float values[] = {1.0f, 1.5f, 2.0f, 3.0f, 4.0f, 6.0f};
    return values[std::clamp(Ruby::choice("tps"), 0, 5)];
}

int autoClickCps() {
    static constexpr int values[] = {1, 2, 3, 4, 5, 6, 8, 10, 12, 15};
    return values[std::clamp(Ruby::choice("auto-click-cps"), 0, 9)];
}

float autoRestartDelay() {
    static constexpr float values[] = {0.0f, 0.25f, 0.5f, 1.0f, 2.0f};
    return values[std::clamp(Ruby::choice("auto-restart-delay"), 0, 4)];
}

float noclipLimitAccuracy() {
    static constexpr float values[] = {50.0f, 75.0f, 90.0f, 95.0f, 99.0f, 100.0f};
    return values[std::clamp(Ruby::choice("noclip-limit-value"), 0, 5)];
}

float autoCheckpointInterval() {
    static constexpr float values[] = {0.5f, 1.0f, 2.0f, 5.0f, 10.0f};
    return values[std::clamp(Ruby::choice("auto-checkpoint-interval"), 0, 4)];
}

float playerScaleValue() {
    static constexpr float values[] = {0.5f, 0.75f, 1.0f, 1.25f, 1.5f, 2.0f};
    return values[std::clamp(Ruby::choice("player-scale"), 0, 5)];
}

int playerOpacityValue() {
    static constexpr int values[] = {64, 128, 191, 255};
    return values[std::clamp(Ruby::choice("player-opacity"), 0, 3)];
}

float colorSpeedValue() {
    static constexpr float values[] = {0.35f, 0.8f, 1.5f, 2.8f};
    return values[std::clamp(Ruby::choice("color-speed"), 0, 3)];
}

bool safeMode() {
    return Ruby::on("safe-mode");
}

void randomizeColorsInternal() {
    float h = static_cast<float>(randInt(0, 359)) / 360.0f;
    g.randomC1 = hsvToRgb(h, 0.85f, 1.0f);
    g.randomC2 = hsvToRgb(h + 0.13f, 0.65f, 1.0f);
    g.randomColorsValid = true;
    g.forceRandom = true;
}

bool randomColorsRequested() {
    return Ruby::on("random-color-attempt") || Ruby::on("random-color-level") || g.forceRandom;
}

void applyColors(PlayerObject* p, bool second, cocos2d::ccColor3B const& c1, cocos2d::ccColor3B const& c2,
                 bool& overridden) {
    if (!p) return;
    if (second) {
        p->setColor(c1);
        p->setSecondColor(c2);
        overridden = true;
    }
    else {
        p->setColor(c1);
        p->setSecondColor(c2);
        overridden = true;
    }
}

void restorePlayerColors(PlayerObject* p, SavedColors const& saved, bool p2, bool& overridden) {
    if (!p) return;
    p->setColor(p2 ? saved.p2c1 : saved.p1c1);
    p->setSecondColor(p2 ? saved.p2c2 : saved.p1c2);
    overridden = false;
}

void applyPresetColors(PlayerObject* p, int mode, float t, float speed, bool p2, bool& overridden) {
    if (!p) return;
    cocos2d::ccColor3B c1{255, 255, 255};
    cocos2d::ccColor3B c2{255, 255, 255};

    switch (mode) {
        case 1: c1 = {222, 28, 48}; c2 = {255, 104, 122}; break;
        case 2: c1 = {255, 198, 60}; c2 = {255, 238, 168}; break;
        case 3: c1 = {250, 250, 255}; c2 = {208, 214, 232}; break;
        case 4: c1 = {30, 220, 255}; c2 = {164, 246, 255}; break;
        case 5: c1 = {255, 56, 214}; c2 = {255, 176, 244}; break;
        case 6: c1 = {34, 228, 128}; c2 = {172, 255, 210}; break;
        case 7: {
            float h = std::fmod(t * speed * 0.22f + (p2 ? 0.08f : 0.0f), 1.0f);
            c1 = hsvToRgb(h, 0.95f, 1.0f);
            c2 = hsvToRgb(h + 0.12f, 0.75f, 1.0f);
            break;
        }
        case 8: {
            float pulse = 0.62f + 0.38f * (0.5f + 0.5f * std::sin(t * speed * 4.2f + (p2 ? 1.6f : 0.0f)));
            int bright = static_cast<int>(std::clamp(pulse, 0.0f, 1.0f) * 255.0f);
            c1 = {static_cast<GLubyte>(std::min(255, bright + 20)), static_cast<GLubyte>(bright / 6),
                  static_cast<GLubyte>(bright / 4 + 14)};
            c2 = {static_cast<GLubyte>(std::min(255, bright + 50)), static_cast<GLubyte>(bright / 2),
                  static_cast<GLubyte>(bright / 2 + 30)};
            break;
        }
        case 9: {
            bool phase = (static_cast<int>(t * speed * 1.6f) % 2) == 0;
            if (phase) {
                c1 = {222, 28, 48};
                c2 = {255, 104, 122};
            }
            else {
                c1 = {255, 198, 60};
                c2 = {255, 238, 168};
            }
            break;
        }
        default:
            return;
    }

    // Subtle player 2 variation keeps two-player levels readable.
    if (p2 && mode != 7 && mode != 9) {
        std::swap(c1, c2);
    }
    p->setColor(c1);
    p->setSecondColor(c2);
    overridden = true;
}

void updatePlayerVisuals(PlayLayer* pl, float dt) {
    if (!pl) return;
    g.visualTime += dt;

    bool hideP1 = Ruby::on("hide-player");
    bool hideP2 = Ruby::on("hide-player-2");
    bool hideWave = Ruby::on("hide-wave-trail");
    bool hideParticles = Ruby::on("hide-player-particles");
    unsigned char opacity = static_cast<unsigned char>(playerOpacityValue());
    float scale = playerScaleValue();
    int rotMode = Ruby::choice("rotation-mode");
    int colorMode = Ruby::choice("color-mode");
    float speed = colorSpeedValue();

    auto applyOne = [&](PlayerObject* p, bool p2) {
        if (!p) return;
        bool hide = p2 ? hideP2 : hideP1;
        bool& hiddenFlag = p2 ? g.hiddenP2 : g.hiddenP1;
        bool& scaleFlag = p2 ? g.scaleOverridden2 : g.scaleOverridden1;
        bool& opacityFlag = p2 ? g.opacityOverridden2 : g.opacityOverridden1;
        bool& colorFlag = p2 ? g.colorOverridden2 : g.colorOverridden1;

        if (hide) {
            p->setVisible(false);
            hiddenFlag = true;
        }
        else if (hiddenFlag) {
            p->setVisible(true);
            hiddenFlag = false;
        }

        if (p->m_waveTrail) {
            p->m_waveTrail->setVisible(!hideWave);
        }
        if (p->m_trailingParticles) {
            p->m_trailingParticles->setVisible(!hideParticles);
        }

        // Leave the game's own alpha and size triggers alone at the default
        // values. Only override while a non-default option is selected, and
        // restore the default once when the option is turned back.
        if (opacity < 255) {
            p->setOpacity(opacity);
            opacityFlag = true;
        }
        else if (opacityFlag) {
            p->setOpacity(255);
            opacityFlag = false;
        }

        if (std::abs(scale - 1.0f) > 0.001f) {
            p->setScale(scale);
            scaleFlag = true;
        }
        else if (scaleFlag) {
            p->setScale(1.0f);
            scaleFlag = false;
        }

        switch (rotMode) {
            case 1: p->setRotation(0.0f); break;
            case 2: p->setRotation(180.0f); break;
            case 3: p->setRotation(90.0f); break;
            case 4: p->setRotation(-90.0f); break;
            default: break;
        }

        if (randomColorsRequested()) {
            if (!g.randomColorsValid) {
                randomizeColorsInternal();
            }
            applyColors(p, p2, g.randomC1, g.randomC2, colorFlag);
        }
        else if (colorMode == 0) {
            if (colorFlag) {
                restorePlayerColors(p, g.saved, p2, colorFlag);
            }
        }
        else {
            applyPresetColors(p, colorMode, g.visualTime, speed, p2, colorFlag);
        }
    };

    applyOne(pl->m_player1, false);
    applyOne(pl->m_player2, true);

    if (Ruby::on("icon-hack-enabled") && Ruby::on("live-icon-preview")) {
        int cube = Ruby::choice("icon-cube") + 1;
        if (pl->m_player1) pl->m_player1->updatePlayerFrame(cube);
        if (pl->m_player2) pl->m_player2->updatePlayerFrame(cube);
    }
}

void releaseAutoClick(PlayLayer* pl) {
    if (!pl) return;
    if (g.autoClickHeld) {
        pl->handleButton(false, 1, true);
        g.autoClickHeld = false;
    }
    g.autoClickRelease = 0.0f;
}

void updateAutoClick(PlayLayer* pl, float dt) {
    if (!pl) return;
    bool want = Ruby::on("auto-click") && !safeMode() && !RubyReplay::isPlaying();
    if (want && Ruby::on("practice-auto-click") && !pl->m_isPracticeMode) {
        want = false;
    }
    auto* p1 = pl->m_player1;
    if (!want || !p1 || p1->m_isDead || pl->m_hasCompletedLevel) {
        releaseAutoClick(pl);
        g.autoClickTimer = 0.0f;
        g.autoClickWasActive = false;
        return;
    }

    int mode = Ruby::choice("auto-click-mode");
    float interval = 1.0f / static_cast<float>(std::max(1, autoClickCps()));
    g.autoClickWasActive = true;

    if (mode == 1) {
        // Hold: keep the jump button down.
        g.autoClickRelease = 0.0f;
        if (!g.autoClickHeld) {
            pl->handleButton(true, 1, true);
            g.autoClickHeld = true;
        }
        return;
    }

    if (mode == 2) {
        // Smart: tap only while the cube is on the floor.
        if (g.autoClickRelease > 0.0f) {
            g.autoClickRelease -= dt;
            if (g.autoClickRelease <= 0.0f) {
                releaseAutoClick(pl);
            }
        }
        g.autoClickTimer += dt;
        if (g.autoClickTimer >= interval) {
            g.autoClickTimer = 0.0f;
            bool grounded = p1->m_isOnGround || p1->m_isOnGround2;
            if (grounded && !g.autoClickHeld) {
                pl->handleButton(true, 1, true);
                g.autoClickHeld = true;
                g.autoClickRelease = 0.07f;
            }
        }
        return;
    }

    // Pulse: toggle down and up every half period.
    float half = interval * 0.5f;
    g.autoClickTimer += dt;
    while (g.autoClickTimer >= half) {
        g.autoClickTimer -= half;
        if (g.autoClickHeld) {
            pl->handleButton(false, 1, true);
            g.autoClickHeld = false;
        }
        else {
            pl->handleButton(true, 1, true);
            g.autoClickHeld = true;
        }
    }
}

std::string levelName(PlayLayer* pl) {
    if (pl && pl->m_level) return pl->m_level->m_levelName;
    return "";
}

} // namespace

void init() {
    g = Runtime{};
    g.sessionStart = static_cast<double>(std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count()) / 1000.0;
    g.tpsLast = std::chrono::steady_clock::now();
    g.forceRandom = false;
}

float schedulerDelta(float dt) {
    if (safeMode()) return dt;
    if (Ruby::choice("speed-scope") != 0) return dt;
    float mul = speedValue();
    if (std::abs(mul - 1.0f) < 0.001f) return dt;
    return dt * mul;
}

float gameplayDelta(GJBaseGameLayer* layer, float dt) {
    if (!layer || layer != PlayLayer::get()) return dt;
    if (safeMode()) return dt;
    float factor = tpsValue();
    if (Ruby::choice("speed-scope") == 1) {
        factor *= speedValue();
    }
    return dt * factor;
}

void onPlayLayerInit(PlayLayer* pl) {
    g.pl = pl;
    g.sessionTimer = 0.0;
    g.noclipTicks = 0;
    g.noclipBypassed = 0;
    g.flashTimer = 0.0f;
    g.debugDrawOn = false;
    g.progressHidden = false;
    g.infoHidden = false;
    g.autoClickTimer = 0.0f;
    g.autoClickRelease = 0.0f;
    g.autoClickHeld = false;
    g.checkpointTimer = 0.0f;
    g.restartTimer = -1.0f;
    g.hiddenP1 = false;
    g.hiddenP2 = false;
    g.scaleOverridden1 = false;
    g.scaleOverridden2 = false;
    g.opacityOverridden1 = false;
    g.opacityOverridden2 = false;
    g.colorOverridden1 = false;
    g.colorOverridden2 = false;
    g.randomColorsValid = false;
    g.forceRandom = false;
    g.visualTime = 0.0f;
    g.tpsCounter = 0;
    g.tpsLast = std::chrono::steady_clock::now();

    if (pl) {
        auto* p1 = pl->m_player1;
        auto* p2 = pl->m_player2;
        if (p1) {
            g.saved.p1c1 = p1->m_playerColor1;
            g.saved.p1c2 = p1->m_playerColor2;
        }
        if (p2) {
            g.saved.p2c1 = p2->m_playerColor1;
            g.saved.p2c2 = p2->m_playerColor2;
        }
    }

    Ruby::applyIconSettings();

    if (pl) {
        applyLevelSettings(pl);
        if (Ruby::on("start-practice") && !pl->m_isPracticeMode) {
            pl->togglePracticeMode(true);
        }
        if (Ruby::on("random-color-level")) {
            randomizeColorsInternal();
        }
        if (Ruby::on("random-icon-level")) {
            int cube = randInt(1, 12);
            if (pl->m_player1) pl->m_player1->updatePlayerFrame(cube);
            if (pl->m_player2) pl->m_player2->updatePlayerFrame(cube);
        }
    }

    RubyReplay::onLevelInit(pl);
}

void applyLevelSettings(PlayLayer* pl) {
    if (!pl) return;
    bool safe = safeMode();
    pl->toggleIgnoreDamage(Ruby::on("ignore-damage") && !safe);
    pl->toggleBGEffectVisibility(!Ruby::on("no-bg-effects"));
    pl->toggleGroundVisibility(!Ruby::on("hide-ground"));
    pl->toggleMGVisibility(!Ruby::on("hide-middleground"));
    pl->toggleHideAttempts(Ruby::on("hide-attempts"));

    bool wantDebug = Ruby::on("show-hitboxes") && !safe;
    if (wantDebug != g.debugDrawOn) {
        pl->toggleDebugDraw();
        g.debugDrawOn = wantDebug;
    }

    bool wantProgressHidden = Ruby::on("hide-progress");
    if (wantProgressHidden != g.progressHidden) {
        pl->toggleProgressbar();
        g.progressHidden = wantProgressHidden;
    }

    bool wantInfoHidden = Ruby::on("hide-info");
    if (wantInfoHidden != g.infoHidden) {
        pl->toggleInfoLabel();
        g.infoHidden = wantInfoHidden;
    }
}

void onBaseUpdateAfter(GJBaseGameLayer* layer) {
    if (!layer || layer != PlayLayer::get()) return;
    g.noclipTicks = std::min(g.noclipTicks + 1, 100000000);
    g.tpsCounter++;
    auto now = std::chrono::steady_clock::now();
    double elapsed = std::chrono::duration<double>(now - g.tpsLast).count();
    if (elapsed >= 0.5) {
        g.tpsEstimate = static_cast<float>(static_cast<double>(g.tpsCounter) / elapsed);
        g.tpsCounter = 0;
        g.tpsLast = now;
    }
}

void onPlayLayerPostUpdate(PlayLayer* pl, float dt) {
    if (!pl) return;

    g.sessionTimer += dt;
    if (g.flashTimer > 0.0f) {
        g.flashTimer = std::max(0.0f, g.flashTimer - dt);
    }

    // Auto restart countdown.
    if (g.restartTimer >= 0.0f) {
        bool stillAllowed = Ruby::on("auto-restart") && !safeMode() &&
                            (!Ruby::on("practice-auto-restart") || pl->m_isPracticeMode);
        if (!stillAllowed) {
            g.restartTimer = -1.0f;
        }
        else {
            g.restartTimer -= dt;
            if (g.restartTimer <= 0.0f) {
                g.restartTimer = -1.0f;
                releaseAutoClick(pl);
                pl->resetLevel();
                return;
            }
        }
    }

    updateAutoClick(pl, dt);

    // Automatic practice checkpoints.
    bool checkpointAllowed = pl->m_isPracticeMode && Ruby::on("auto-checkpoint") && !pl->m_hasCompletedLevel;
    auto* p1 = pl->m_player1;
    if (checkpointAllowed && p1 && !p1->m_isDead) {
        g.checkpointTimer += dt;
        float interval = autoCheckpointInterval();
        if (g.checkpointTimer >= interval) {
            g.checkpointTimer = 0.0f;
            if (Ruby::on("replace-checkpoints")) {
                pl->removeAllCheckpoints();
            }
            pl->createCheckpoint();
        }
    }

    updatePlayerVisuals(pl, dt);
}

bool interceptDestroyPlayer(PlayLayer* pl, PlayerObject* player, GameObject* object) {
    (void)object;
    if (!pl || !player) return false;
    if (g.forceKill) return false;
    if (safeMode()) return false;

    bool practiceOnly = Ruby::on("practice-noclip") && pl->m_isPracticeMode;
    bool noclipAvailable = Ruby::on("noclip") || practiceOnly;
    if (!noclipAvailable) return false;

    bool isP1 = player == pl->m_player1;
    bool isP2 = player == pl->m_player2;
    if (!isP1 && !isP2) return false;
    if (isP1 && !Ruby::on("noclip-p1")) return false;
    if (isP2 && !Ruby::on("noclip-p2")) return false;

    g.noclipBypassed = std::min(g.noclipBypassed + 1, 100000000);
    if (Ruby::on("noclip-flash")) {
        g.flashTimer = 0.16f;
    }

    if (Ruby::on("noclip-limit") || Ruby::on("auto-safe-mode")) {
        float accuracy = getNoclipAccuracy();
        if (accuracy + 0.001f < noclipLimitAccuracy()) {
            if (Ruby::on("auto-safe-mode")) {
                Ruby::setOn("noclip", false);
                if (Ruby::on("practice-noclip")) {
                    Ruby::setOn("practice-noclip", false);
                }
            }
            // Noclip Accuracy Limit ends the attempt. Auto Safe Mode also
            // switches noclip off so the next attempt is unprotected.
            return false;
        }
    }
    return true;
}

void afterDestroyPlayer(PlayLayer* pl, PlayerObject* player) {
    (void)player;
    if (!pl) return;
    if (safeMode()) return;
    if (!Ruby::on("auto-restart")) return;
    if (Ruby::on("practice-auto-restart") && !pl->m_isPracticeMode) return;
    g.restartTimer = autoRestartDelay();
    if (g.restartTimer <= 0.0f) {
        g.restartTimer = 0.0001f;
    }
}

void onResetLevel(PlayLayer* pl) {
    if (!pl) return;
    g.noclipTicks = 0;
    g.noclipBypassed = 0;
    g.flashTimer = 0.0f;
    g.checkpointTimer = 0.0f;
    g.restartTimer = -1.0f;
    g.forceRandom = false;
    releaseAutoClick(pl);

    if (Ruby::on("random-color-attempt")) {
        randomizeColorsInternal();
    }
    else if (!Ruby::on("random-color-level")) {
        g.randomColorsValid = false;
    }

    if (Ruby::on("random-icon-attempt")) {
        int cube = randInt(1, 12);
        if (pl->m_player1) pl->m_player1->updatePlayerFrame(cube);
        if (pl->m_player2) pl->m_player2->updatePlayerFrame(cube);
    }

    RubyReplay::onLevelReset(pl);

    if (pl->m_isPracticeMode && Ruby::on("checkpoint-on-death")) {
        if (Ruby::on("replace-checkpoints")) {
            pl->removeAllCheckpoints();
        }
        pl->createCheckpoint();
    }

    if (Ruby::on("start-practice") && !pl->m_isPracticeMode) {
        pl->togglePracticeMode(true);
    }
}

void onLevelComplete(PlayLayer* pl) {
    g.restartTimer = -1.0f;
    releaseAutoClick(pl);
    RubyReplay::onLevelComplete(pl);
}

void onQuit(PlayLayer* pl) {
    releaseAutoClick(pl);
    RubyReplay::onLevelQuit(pl);
    g.pl = nullptr;
}

void onStartGame(PlayLayer* pl) {
    if (!pl) return;
    if (pl->m_isPracticeMode && Ruby::on("practice-music") && !safeMode()) {
        pl->playPracticeMusic();
    }
}

void onPracticeToggled(PlayLayer* pl, bool practiceMode) {
    if (!pl || !practiceMode) return;
    if (Ruby::on("practice-music") && !safeMode()) {
        pl->playPracticeMusic();
    }
}

bool interceptHandleButton(GJBaseGameLayer* layer, bool down, int button, bool isPlayer1) {
    if (RubyReplay::handleButton(layer, down, button, isPlayer1)) {
        return true;
    }
    if (down && layer == PlayLayer::get()) {
        g.totalClicks++;
        auto now = std::chrono::steady_clock::now();
        g.clickTimes.push_back(now);
        while (!g.clickTimes.empty() &&
               std::chrono::duration_cast<std::chrono::milliseconds>(now - g.clickTimes.front()).count() > 1000) {
            g.clickTimes.pop_front();
        }
    }
    return false;
}

void onConfigChanged() {
    if (auto* pl = PlayLayer::get()) {
        applyLevelSettings(pl);
        if (!Ruby::on("auto-click")) {
            releaseAutoClick(pl);
        }
    }
    if (auto* gm = GameManager::get()) {
        if (auto* pl = PlayLayer::get()) {
            // Keep live icon colors in sync even when Icon Hack is turned off.
            if (!Ruby::on("icon-hack-enabled") && !Ruby::on("color-mode")) {
                // Nothing to do; PlayLayer visuals restore saved colors on Normal mode.
            }
            (void)gm;
            (void)pl;
        }
    }
}

bool runAction(std::string_view key, std::string& message) {
    auto* pl = PlayLayer::get();
    auto* gm = GameManager::get();
    auto requireLevel = [&]() -> bool {
        if (!pl) {
            message = "No level is active.";
            return false;
        }
        return true;
    };
    auto randomizeColorPair = [&]() {
        randomizeColorsInternal();
    };

    // -----------------------------------------------------------------
    // Global actions
    // -----------------------------------------------------------------
    if (key == "restart-level") {
        if (!requireLevel()) return false;
        pl->resetLevel();
        message = "Level restarted.";
        return true;
    }
    if (key == "exit-level") {
        if (!requireLevel()) return false;
        pl->onQuit();
        message = "Leaving level.";
        return true;
    }
    if (key == "complete-level") {
        if (!requireLevel()) return false;
        if (safeMode()) {
            message = "Safe Mode blocks Complete Level.";
            return false;
        }
        pl->levelComplete();
        message = "Level completion sent.";
        return true;
    }
    if (key == "kill-player") {
        if (!requireLevel()) return false;
        if (!pl->m_player1) {
            message = "Player 1 is not ready.";
            return false;
        }
        g.forceKill = true;
        pl->destroyPlayer(pl->m_player1, nullptr);
        g.forceKill = false;
        message = "Player killed.";
        return true;
    }
    if (key == "toggle-pause") {
        if (!requireLevel()) return false;
        if (pl->m_isPaused) {
            pl->resume();
            message = "Resumed.";
        }
        else {
            pl->pauseGame(false);
            message = "Paused.";
        }
        return true;
    }
    if (key == "disable-cheats") {
        Ruby::setOn("safe-mode", false);
        Ruby::setOn("noclip", false);
        Ruby::setOn("practice-noclip", false);
        Ruby::setOn("ignore-damage", false);
        Ruby::setOn("auto-click", false);
        Ruby::setOn("auto-restart", false);
        Ruby::setOn("show-hitboxes", false);
        Ruby::setChoice("speedhack", 3);
        Ruby::setChoice("speed-scope", 0);
        Ruby::setChoice("tps", 0);
        g.forceRandom = false;
        RubyReplay::stopAll();
        message = "Cheats disabled.";
        return true;
    }
    if (key == "apply-noclip-preset") {
        Ruby::setOn("safe-mode", false);
        Ruby::setOn("noclip", true);
        Ruby::setOn("noclip-p1", true);
        Ruby::setOn("noclip-p2", true);
        Ruby::setOn("noclip-accuracy", true);
        Ruby::setOn("noclip-flash", true);
        Ruby::setOn("noclip-limit", false);
        Ruby::setOn("auto-safe-mode", false);
        message = "Noclip preset applied.";
        return true;
    }

    // -----------------------------------------------------------------
    // Player actions
    // -----------------------------------------------------------------
    if (key == "apply-ruby-colors") {
        Ruby::setChoice("color-mode", 1);
        message = "Ruby colors applied.";
        return true;
    }
    if (key == "apply-gold-colors") {
        Ruby::setChoice("color-mode", 2);
        message = "Gold colors applied.";
        return true;
    }
    if (key == "apply-rainbow-colors") {
        Ruby::setChoice("color-mode", 7);
        message = "Rainbow colors applied.";
        return true;
    }
    if (key == "reset-player-colors") {
        Ruby::setChoice("color-mode", 0);
        Ruby::setOn("random-color-attempt", false);
        Ruby::setOn("random-color-level", false);
        g.forceRandom = false;
        g.randomColorsValid = false;
        message = "Player colors reset.";
        return true;
    }
    if (key == "randomize-colors-now") {
        Ruby::setOn("random-color-attempt", true);
        randomizeColorPair();
        message = "Random colors picked.";
        return true;
    }

    // -----------------------------------------------------------------
    // Practice actions
    // -----------------------------------------------------------------
    if (key == "toggle-practice") {
        if (!requireLevel()) return false;
        pl->togglePracticeMode(!pl->m_isPracticeMode);
        message = pl->m_isPracticeMode ? "Practice mode on." : "Practice mode off.";
        return true;
    }
    if (key == "restart-from-start") {
        if (!requireLevel()) return false;
        pl->resetLevelFromStart();
        message = "Restarted from the start.";
        return true;
    }
    if (key == "restart-from-checkpoint") {
        if (!requireLevel()) return false;
        pl->resetLevel();
        message = "Restarted from checkpoint.";
        return true;
    }
    if (key == "create-checkpoint-now") {
        if (!requireLevel()) return false;
        if (!pl->m_isPracticeMode) {
            message = "Practice mode is required.";
            return false;
        }
        if (Ruby::on("replace-checkpoints")) {
            pl->removeAllCheckpoints();
        }
        pl->createCheckpoint();
        message = "Checkpoint created.";
        return true;
    }
    if (key == "remove-checkpoints-now") {
        if (!requireLevel()) return false;
        pl->removeAllCheckpoints();
        message = "Checkpoints removed.";
        return true;
    }
    if (key == "toggle-practice-music-now") {
        if (!requireLevel()) return false;
        pl->toggleMusicInPractice();
        message = "Practice music toggled.";
        return true;
    }
    if (key == "reset-checkpoint-timer") {
        g.checkpointTimer = 0.0f;
        message = "Checkpoint timer reset.";
        return true;
    }

    // -----------------------------------------------------------------
    // Labels actions
    // -----------------------------------------------------------------
    if (key == "hud-reset") {
        for (auto const& cat : Ruby::categories()) {
            for (auto const& item : cat.items) {
                if (!item.key.starts_with("hud-")) continue;
                if (item.type == Ruby::FType::Toggle) {
                    Ruby::setOn(item.key, item.defaultIndex != 0);
                }
                else if (item.type == Ruby::FType::Choice) {
                    Ruby::setChoice(item.key, item.defaultIndex);
                }
            }
        }
        message = "HUD reset to defaults.";
        return true;
    }
    if (key == "hud-toggle") {
        Ruby::setOn("hud-enabled", !Ruby::on("hud-enabled"));
        message = Ruby::on("hud-enabled") ? "HUD on." : "HUD off.";
        return true;
    }

    // -----------------------------------------------------------------
    // Replay actions
    // -----------------------------------------------------------------
    if (key == "replay-record-toggle") {
        if (!requireLevel()) return false;
        if (RubyReplay::isRecording()) {
            RubyReplay::stopRecording(true);
            message = "Recording stopped.";
        }
        else {
            pl->resetLevelFromStart();
            RubyReplay::startRecording();
            message = "Recording from the start.";
        }
        return true;
    }
    if (key == "replay-play-toggle") {
        if (RubyReplay::isPlaying()) {
            RubyReplay::stopPlayback();
            message = "Replay stopped.";
            return true;
        }
        if (!RubyReplay::hasEvents()) {
            message = "No replay inputs in memory.";
            return false;
        }
        if (!requireLevel()) return false;
        RubyReplay::playFromStart();
        message = "Replay playing from the start.";
        return true;
    }
    if (key == "replay-start-record") {
        if (!requireLevel()) return false;
        pl->resetLevelFromStart();
        RubyReplay::startRecording();
        message = "Recording from the start.";
        return true;
    }
    if (key == "replay-start-play") {
        if (!RubyReplay::hasEvents()) {
            message = "No replay inputs in memory.";
            return false;
        }
        if (!requireLevel()) return false;
        RubyReplay::playFromStart();
        message = "Replay playing from the start.";
        return true;
    }
    if (key == "replay-stop") {
        RubyReplay::stopAll();
        message = "Replay stopped.";
        return true;
    }
    if (key == "replay-clear") {
        RubyReplay::clear();
        message = "Replay inputs cleared.";
        return true;
    }
    if (key == "replay-save-1" || key == "replay-save-2" || key == "replay-save-3") {
        int slot = key.back() - '0';
        if (!RubyReplay::hasEvents()) {
            message = "Nothing to save yet.";
            return false;
        }
        RubyReplay::saveSlot(slot);
        message = "Saved replay to slot " + std::to_string(slot) + ".";
        return true;
    }
    if (key == "replay-load-1" || key == "replay-load-2" || key == "replay-load-3") {
        int slot = key.back() - '0';
        message = RubyReplay::loadSlot(slot) ? "Loaded replay from slot " + std::to_string(slot) + "."
                                             : "Slot " + std::to_string(slot) + " is empty.";
        return true;
    }
    if (key == "replay-delete-1" || key == "replay-delete-2" || key == "replay-delete-3") {
        int slot = key.back() - '0';
        RubyReplay::deleteSlot(slot);
        message = "Deleted replay slot " + std::to_string(slot) + ".";
        return true;
    }
    if (key == "replay-summary") {
        bool ok = geode::utils::clipboard::write(RubyReplay::summary());
        message = ok ? "Replay summary copied." : "Could not access the clipboard.";
        return ok;
    }

    // -----------------------------------------------------------------
    // Creator actions
    // -----------------------------------------------------------------
    if (key.starts_with("copy-")) {
        std::string text;
        if (key == "copy-level-id") {
            if (!requireLevel() || !pl->m_level) return false;
            text = std::to_string(static_cast<int>(pl->m_level->m_levelID));
        }
        else if (key == "copy-level-name") {
            if (!requireLevel() || !pl->m_level) return false;
            text = pl->m_level->m_levelName;
        }
        else if (key == "copy-level-stats") {
            if (!requireLevel() || !pl->m_level) return false;
            auto* lvl = pl->m_level;
            text = "Level: " + lvl->m_levelName + "\nID: " + std::to_string(static_cast<int>(lvl->m_levelID)) +
                   "\nCreator: " + lvl->m_creatorName + "\nBest: " + std::to_string(static_cast<int>(lvl->m_normalPercent)) +
                   "%\nAttempts: " + std::to_string(static_cast<int>(lvl->m_attempts));
        }
        else if (key == "copy-player-pos") {
            if (!requireLevel() || !pl->m_player1) return false;
            auto pos = pl->m_player1->getPosition();
            text = "x=" + std::to_string(pos.x) + " y=" + std::to_string(pos.y) +
                   " vy=" + std::to_string(pl->m_player1->m_yVelocity);
        }
        else if (key == "copy-session-stats") {
            text = "FPS: " + std::to_string(static_cast<int>(1.0f / std::max(0.0001f, CCDirector::get()->getActualDeltaTime()))) +
                   "\nTPS: " + std::to_string(static_cast<int>(g.tpsEstimate)) +
                   "\nClicks: " + std::to_string(g.totalClicks) +
                   "\nNoclip accuracy: " + std::to_string(static_cast<int>(getNoclipAccuracy())) + "%" +
                   "\nReplay: " + RubyReplay::statusText() + " (" + std::to_string(RubyReplay::eventCount()) + " events)";
        }
        if (text.empty()) {
            message = "Nothing to copy.";
            return false;
        }
        bool ok = geode::utils::clipboard::write(text);
        message = ok ? "Copied to clipboard." : "Could not access the clipboard.";
        return ok;
    }

    // -----------------------------------------------------------------
    // Icon actions
    // -----------------------------------------------------------------
    if (key == "icon-randomize") {
        Ruby::setChoice("icon-cube", randInt(0, 11));
        message = "Cube icon randomized.";
        return true;
    }
    if (key == "icon-randomize-all") {
        Ruby::setOn("icon-hack-enabled", true);
        Ruby::setChoice("icon-cube", randInt(0, 11));
        Ruby::setChoice("icon-ship", randInt(0, 7));
        Ruby::setChoice("icon-ball", randInt(0, 7));
        Ruby::setChoice("icon-ufo", randInt(0, 7));
        Ruby::setChoice("icon-wave", randInt(0, 7));
        Ruby::setChoice("icon-robot", randInt(0, 7));
        Ruby::setChoice("icon-spider", randInt(0, 7));
        Ruby::setChoice("icon-swing", randInt(0, 7));
        Ruby::setChoice("icon-color-1", randInt(0, 11));
        Ruby::setChoice("icon-color-2", randInt(0, 11));
        Ruby::setChoice("icon-death-effect", randInt(0, 5));
        message = "All icons randomized.";
        return true;
    }
    if (key == "icon-apply") {
        Ruby::setOn("icon-hack-enabled", true);
        Ruby::applyIconSettings();
        message = "Icon Hack applied.";
        return true;
    }
    if (key == "icon-reset") {
        Ruby::setOn("icon-glow", false);
        Ruby::setOn("icon-hack-enabled", false);
        Ruby::restoreOriginalIcons(true);
        if (pl) {
            if (pl->m_player1) pl->m_player1->updatePlayerFrame(gm ? static_cast<int>(gm->m_playerFrame) : 1);
            if (pl->m_player2) pl->m_player2->updatePlayerFrame(gm ? static_cast<int>(gm->m_playerFrame) : 1);
        }
        message = "Original icons restored.";
        return true;
    }
    if (key == "icon-ruby-preset") {
        Ruby::setOn("icon-hack-enabled", true);
        Ruby::setChoice("icon-cube", 3);
        Ruby::setChoice("icon-color-1", 0);
        Ruby::setChoice("icon-color-2", 4);
        Ruby::setOn("icon-glow", true);
        Ruby::applyIconSettings();
        message = "Ruby icon preset applied.";
        return true;
    }

    message = "Unknown action.";
    return false;
}

float getNoclipAccuracy() {
    if (g.noclipTicks <= 0 && g.noclipBypassed <= 0) return 100.0f;
    double denom = static_cast<double>(std::max(1, g.noclipTicks + g.noclipBypassed));
    double acc = 100.0 * (1.0 - static_cast<double>(g.noclipBypassed) / denom);
    return static_cast<float>(std::clamp(acc, 0.0, 100.0));
}

int getNoclipDeaths() { return g.noclipBypassed; }
int getNoclipTicks() { return g.noclipTicks; }
float getNoclipFlash() { return g.flashTimer; }
float getTpsEstimate() { return g.tpsEstimate; }
float getSpeedMultiplier() { return speedValue(); }
int getTpsTarget() {
    static constexpr int values[] = {60, 90, 120, 180, 240, 360};
    return values[std::clamp(Ruby::choice("tps"), 0, 5)];
}
bool isAutoClickHeld() { return g.autoClickHeld; }
bool isForceKill() { return g.forceKill; }
float getVisualTime() { return g.visualTime; }

bool isNoclipActive() {
    if (safeMode()) return false;
    if (Ruby::on("noclip")) return true;
    auto* pl = PlayLayer::get();
    return pl && Ruby::on("practice-noclip") && pl->m_isPracticeMode;
}

int getCps() {
    auto now = std::chrono::steady_clock::now();
    while (!g.clickTimes.empty() &&
           std::chrono::duration_cast<std::chrono::milliseconds>(now - g.clickTimes.front()).count() > 1000) {
        g.clickTimes.pop_front();
    }
    return static_cast<int>(g.clickTimes.size());
}

int getTotalClicks() { return g.totalClicks; }

double getSessionSeconds() {
    auto now = std::chrono::steady_clock::now();
    auto start = std::chrono::steady_clock::time_point(std::chrono::duration_cast<std::chrono::steady_clock::duration>(
        std::chrono::duration<double>(g.sessionStart)));
    return std::max(0.0, std::chrono::duration<double>(now - start).count());
}

} // namespace RubyGame
