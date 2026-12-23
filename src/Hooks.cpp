#include "Config.hpp"
#include "Game.hpp"
#include "Replay.hpp"

#include <Geode/Geode.hpp>
#include <Geode/binding/GJBaseGameLayer.hpp>
#include <Geode/binding/GJGameLevel.hpp>
#include <Geode/binding/MenuLayer.hpp>
#include <Geode/binding/PlayLayer.hpp>
#include <Geode/binding/PlayerObject.hpp>
#include <Geode/modify/CCScheduler.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>

using namespace geode::prelude;

class $modify(RubyPlayLayer, PlayLayer) {
    bool init(GJGameLevel* level, bool dontCreateObjects) {
        Ruby::applyIconSettings();
        if (!PlayLayer::init(level, dontCreateObjects)) {
            return false;
        }
        RubyGame::onPlayLayerInit(this);
        return true;
    }

    void postUpdate(float dt) {
        PlayLayer::postUpdate(dt);
        RubyGame::onPlayLayerPostUpdate(this, dt);
    }

    void destroyPlayer(PlayerObject* player, GameObject* object) {
        if (RubyGame::interceptDestroyPlayer(this, player, object)) {
            return;
        }
        PlayLayer::destroyPlayer(player, object);
        RubyGame::afterDestroyPlayer(this, player);
    }

    void resetLevel() {
        PlayLayer::resetLevel();
        RubyGame::onResetLevel(this);
    }

    void togglePracticeMode(bool practiceMode) {
        PlayLayer::togglePracticeMode(practiceMode);
        RubyGame::onPracticeToggled(this, practiceMode);
    }

    void startGame() {
        PlayLayer::startGame();
        RubyGame::onStartGame(this);
    }

    void onQuit() {
        RubyGame::onQuit(this);
        PlayLayer::onQuit();
    }

    void levelComplete() {
        RubyGame::onLevelComplete(this);
        PlayLayer::levelComplete();
    }

    bool shouldDrawDebugHitboxes() {
        return (Ruby::on("show-hitboxes") && !Ruby::on("safe-mode")) || PlayLayer::shouldDrawDebugHitboxes();
    }

    bool shouldDrawHitboxTrail() {
        return Ruby::on("hitbox-trail") || PlayLayer::shouldDrawHitboxTrail();
    }

    bool shouldRecordHitboxTrail() {
        return Ruby::on("hitbox-trail") || PlayLayer::shouldRecordHitboxTrail();
    }

    int getHitboxTrailMax() {
        return Ruby::on("long-hitbox-trail") ? 360 : PlayLayer::getHitboxTrailMax();
    }

    void playGravityEffect(bool flip) {
        if (!Ruby::on("no-gravity-effect")) {
            PlayLayer::playGravityEffect(flip);
        }
    }

    void toggleGlitter(bool visible) {
        PlayLayer::toggleGlitter(Ruby::on("no-glitter") ? false : visible);
    }

    void flipArt(bool flip) {
        if (!Ruby::on("no-flip-art")) {
            PlayLayer::flipArt(flip);
        }
    }
};

class $modify(RubyBaseGameLayer, GJBaseGameLayer) {
    void update(float dt) {
        float scaled = RubyGame::gameplayDelta(this, dt);
        RubyReplay::beforeUpdate(this);
        GJBaseGameLayer::update(scaled);
        RubyReplay::afterUpdate(this);
        RubyGame::onBaseUpdateAfter(this);
    }

    void handleButton(bool down, int button, bool isPlayer1) {
        if (RubyGame::interceptHandleButton(this, down, button, isPlayer1)) {
            return;
        }
        GJBaseGameLayer::handleButton(down, button, isPlayer1);
    }
};

class $modify(RubyScheduler, CCScheduler) {
    void update(float dt) {
        CCScheduler::update(RubyGame::schedulerDelta(dt));
    }
};

class $modify(RubyMenuLayer, MenuLayer) {
    bool init() {
        Ruby::applyIconSettings();
        return MenuLayer::init();
    }
};
