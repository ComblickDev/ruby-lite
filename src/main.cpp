#include "Config.hpp"
#include "Game.hpp"
#include "Overlay.hpp"

#include <Geode/Geode.hpp>
#include <Geode/loader/SettingV3.hpp>

using namespace geode::prelude;

$on_mod(Loaded) {
    Ruby::init();
    Ruby::captureOriginalIcons();
    Ruby::applyIconSettings();
    RubyGame::init();
    RubyUI::install();

    listenForKeybindSettingPresses("open-menu-keybind", [](Keybind const&, bool down, bool repeat, double) {
        if (down && !repeat) {
            RubyUI::toggleMenu();
        }
    });
}

$on_game(TexturesLoaded) {
    RubyUI::attachOverlay();
}

$on_game(TexturesUnloaded) {
    RubyUI::detachOverlay();
}
