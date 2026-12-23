#include "Config.hpp"

#include <Geode/binding/GameManager.hpp>
#include <Geode/binding/PlayLayer.hpp>
#include <Geode/binding/PlayerObject.hpp>

#include <algorithm>
#include <unordered_map>

using namespace geode::prelude;

namespace Ruby {

namespace {

struct SvHash {
    using is_transparent = void;
    size_t operator()(std::string_view sv) const noexcept {
        return std::hash<std::string_view>{}(sv);
    }
};

struct SvEq {
    using is_transparent = void;
    bool operator()(std::string_view a, std::string_view b) const noexcept {
        return a == b;
    }
};

std::unordered_map<std::string, bool, SvHash, SvEq> g_flags;
std::unordered_map<std::string, int, SvHash, SvEq> g_choices;
std::function<void()> g_changeCb;

struct IconSnapshot {
    bool valid = false;
    int frame = 1;
    int ship = 1;
    int ball = 1;
    int bird = 1;
    int dart = 1;
    int robot = 1;
    int spider = 1;
    int swing = 1;
    int color = 0;
    int color2 = 0;
    int glowColor = 0;
    int deathEffect = 1;
    bool glow = false;
};
IconSnapshot g_icons;
bool g_iconsApplied = false;
double g_defaultAnimationInterval = 1.0 / 60.0;

void refreshActivePlayers(GameManager* gm) {
    auto* pl = PlayLayer::get();
    if (!gm || !pl) return;
    ccColor3B c1 = gm->colorForIdx(static_cast<int>(gm->m_playerColor));
    ccColor3B c2 = gm->colorForIdx(static_cast<int>(gm->m_playerColor2));
    for (auto* p : {pl->m_player1, pl->m_player2}) {
        if (!p) continue;
        p->updatePlayerFrame(static_cast<int>(gm->m_playerFrame));
        if (p->m_isShip) p->updatePlayerShipFrame(static_cast<int>(gm->m_playerShip));
        if (p->m_isBird) p->updatePlayerBirdFrame(static_cast<int>(gm->m_playerBird));
        if (p->m_isBall) p->updatePlayerRollFrame(static_cast<int>(gm->m_playerBall));
        if (p->m_isDart) p->updatePlayerDartFrame(static_cast<int>(gm->m_playerDart));
        if (p->m_isRobot) p->updatePlayerRobotFrame(static_cast<int>(gm->m_playerRobot));
        if (p->m_isSpider) p->updatePlayerSpiderFrame(static_cast<int>(gm->m_playerSpider));
        if (p->m_isSwing) p->updatePlayerSwingFrame(static_cast<int>(gm->m_playerSwing));
        p->setColor(c1);
        p->setSecondColor(c2);
        p->updatePlayerGlow();
    }
}

std::string flagKey(std::string_view key) {
    return "f." + std::string(key);
}

std::string choiceKey(std::string_view key) {
    return "c." + std::string(key);
}

void notifyChange() {
    if (g_changeCb) {
        g_changeCb();
    }
}

} // namespace

bool on(std::string_view key) {
    if (auto it = g_flags.find(key); it != g_flags.end()) {
        return it->second;
    }
    if (auto def = findFeature(key)) {
        return def->defaultIndex != 0;
    }
    return false;
}

int choice(std::string_view key) {
    if (auto it = g_choices.find(key); it != g_choices.end()) {
        return it->second;
    }
    if (auto def = findFeature(key)) {
        return def->defaultIndex;
    }
    return 0;
}

void setOn(std::string_view key, bool value) {
    std::string k(key);
    g_flags[k] = value;
    Mod::get()->setSavedValue<bool>(flagKey(key), value);

    if (key.starts_with("icon-") && key != "icon-hack-enabled") {
        if (!on("icon-hack-enabled")) {
            g_flags["icon-hack-enabled"] = true;
            Mod::get()->setSavedValue<bool>(flagKey("icon-hack-enabled"), true);
        }
    }

    if (key == "icon-hack-enabled" || key.starts_with("icon-")) {
        applyIconSettings();
    }
    if (key == "fps-target") {
        applyFpsTarget();
    }
    if (key == "ui-anim-speed" || key == "ui-row-density" || key == "ui-theme" ||
        key == "ui-panel-opacity" || key == "ui-backdrop-dim" || key == "ui-scale" ||
        key == "ui-corner" || key == "ui-icon-size" || key == "ui-icon-opacity" ||
        key == "ui-glass-tint" || key == "ui-accent-intensity" || key == "ui-open-anim" ||
        key == "ui-icon-corner" || key == "ui-columns") {
        // UI-only settings; the change callback refreshes the overlay.
    }
    notifyChange();
}

void setChoice(std::string_view key, int value) {
    int clamped = value;
    if (auto def = findFeature(key)) {
        if (!def->options.empty()) {
            int n = static_cast<int>(def->options.size());
            clamped = ((value % n) + n) % n;
        }
    }
    std::string k(key);
    g_choices[k] = clamped;
    Mod::get()->setSavedValue<int>(choiceKey(key), clamped);

    if (key.starts_with("icon-")) {
        if (key != "icon-hack-enabled" && !on("icon-hack-enabled")) {
            g_flags["icon-hack-enabled"] = true;
            Mod::get()->setSavedValue<bool>(flagKey("icon-hack-enabled"), true);
        }
        applyIconSettings();
    }
    if (key == "fps-target") {
        applyFpsTarget();
    }
    notifyChange();
}

void setChangeCallback(std::function<void()> cb) {
    g_changeCb = std::move(cb);
}

void init() {
    g_flags.clear();
    g_choices.clear();
    auto* mod = Mod::get();

    if (auto* dir = CCDirector::get()) {
        double interval = dir->getAnimationInterval();
        g_defaultAnimationInterval = interval > 0.0 ? interval : (1.0 / 60.0);
    }

    // v1.1.0 added "Default" as the first FPS Target option. Shift old saved
    // values so existing choices keep the same frame limit.
    if (mod->getSavedValue<int>("config-version", 0) < 1) {
        int legacyFps = mod->getSavedValue<int>("c.fps-target", -1);
        if (legacyFps >= 0) {
            mod->setSavedValue<int>("c.fps-target", std::clamp(legacyFps + 1, 0, 7));
        }
        mod->setSavedValue<int>("config-version", 1);
    }

    for (auto const& cat : categories()) {
        for (auto const& item : cat.items) {
            if (item.type == FType::Toggle) {
                g_flags[item.key] = mod->getSavedValue<bool>(flagKey(item.key), item.defaultIndex != 0);
            }
            else if (item.type == FType::Choice) {
                int def = item.defaultIndex;
                if (!item.options.empty()) {
                    int n = static_cast<int>(item.options.size());
                    def = std::clamp(def, 0, n - 1);
                }
                g_choices[item.key] = std::clamp(mod->getSavedValue<int>(choiceKey(item.key), def), 0,
                    item.options.empty() ? 0 : static_cast<int>(item.options.size()) - 1);
            }
        }
    }
    applyFpsTarget();
}

void captureOriginalIcons() {
    auto* gm = GameManager::get();
    if (!gm) return;
    g_icons.valid = true;
    g_icons.frame = static_cast<int>(gm->m_playerFrame);
    g_icons.ship = static_cast<int>(gm->m_playerShip);
    g_icons.ball = static_cast<int>(gm->m_playerBall);
    g_icons.bird = static_cast<int>(gm->m_playerBird);
    g_icons.dart = static_cast<int>(gm->m_playerDart);
    g_icons.robot = static_cast<int>(gm->m_playerRobot);
    g_icons.spider = static_cast<int>(gm->m_playerSpider);
    g_icons.swing = static_cast<int>(gm->m_playerSwing);
    g_icons.color = static_cast<int>(gm->m_playerColor);
    g_icons.color2 = static_cast<int>(gm->m_playerColor2);
    g_icons.glowColor = static_cast<int>(gm->m_playerGlowColor);
    g_icons.deathEffect = static_cast<int>(gm->m_playerDeathEffect);
    g_icons.glow = gm->m_playerGlow;
}

bool isIconHackActive() {
    return on("icon-hack-enabled");
}

void restoreOriginalIcons(bool force) {
    auto* gm = GameManager::get();
    if (!gm || !g_icons.valid) return;
    if (!force && !g_iconsApplied) return;
    gm->setPlayerFrame(g_icons.frame);
    gm->setPlayerShip(g_icons.ship);
    gm->setPlayerBall(g_icons.ball);
    gm->setPlayerBird(g_icons.bird);
    gm->setPlayerDart(g_icons.dart);
    gm->setPlayerRobot(g_icons.robot);
    gm->setPlayerSpider(g_icons.spider);
    gm->setPlayerSwing(g_icons.swing);
    gm->setPlayerColor(g_icons.color);
    gm->setPlayerColor2(g_icons.color2);
    gm->setPlayerColor3(g_icons.glowColor);
    gm->setPlayerDeathEffect(g_icons.deathEffect);
    gm->setPlayerGlow(g_icons.glow);
    g_iconsApplied = false;
    refreshActivePlayers(gm);
}

void applyIconSettings() {
    auto* gm = GameManager::get();
    if (!gm) return;

    if (!on("icon-hack-enabled")) {
        if (g_iconsApplied) {
            restoreOriginalIcons(true);
        }
        return;
    }

    gm->setPlayerFrame(choice("icon-cube") + 1);
    gm->setPlayerShip(choice("icon-ship") + 1);
    gm->setPlayerBall(choice("icon-ball") + 1);
    gm->setPlayerBird(choice("icon-ufo") + 1);
    gm->setPlayerDart(choice("icon-wave") + 1);
    gm->setPlayerRobot(choice("icon-robot") + 1);
    gm->setPlayerSpider(choice("icon-spider") + 1);
    gm->setPlayerSwing(choice("icon-swing") + 1);
    gm->setPlayerColor(choice("icon-color-1"));
    gm->setPlayerColor2(choice("icon-color-2"));
    gm->setPlayerDeathEffect(choice("icon-death-effect") + 1);
    gm->setPlayerGlow(on("icon-glow"));
    g_iconsApplied = true;
    refreshActivePlayers(gm);
}

void applyFpsTarget() {
    static constexpr int targets[] = {0, 60, 90, 120, 144, 240, 480, -1};
    int idx = std::clamp(choice("fps-target"), 0, 7);
    int target = targets[idx];
    auto* dir = CCDirector::get();
    if (!dir) return;
    if (target == 0) {
        dir->setAnimationInterval(g_defaultAnimationInterval);
    }
    else if (target < 0) {
        dir->setAnimationInterval(1.0 / 1000.0);
    }
    else {
        dir->setAnimationInterval(1.0 / static_cast<double>(target));
    }
}

} // namespace Ruby
