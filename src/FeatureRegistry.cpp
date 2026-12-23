#include "Config.hpp"

#include <algorithm>
#include <iterator>

namespace Ruby {

namespace {

FeatureDef tog(std::string key, std::string name, bool def = false, std::string desc = {}) {
    FeatureDef f;
    f.key = std::move(key);
    f.name = std::move(name);
    f.desc = std::move(desc);
    f.type = FType::Toggle;
    f.defaultIndex = def ? 1 : 0;
    return f;
}

FeatureDef chc(std::string key, std::string name, std::vector<std::string> options, int def = 0,
               std::string desc = {}) {
    FeatureDef f;
    f.key = std::move(key);
    f.name = std::move(name);
    f.desc = std::move(desc);
    f.type = FType::Choice;
    f.options = std::move(options);
    f.defaultIndex = def;
    return f;
}

FeatureDef act(std::string key, std::string name, std::string desc = {}, bool dangerous = false) {
    FeatureDef f;
    f.key = std::move(key);
    f.name = std::move(name);
    f.desc = std::move(desc);
    f.type = FType::Action;
    f.dangerous = dangerous;
    return f;
}

std::vector<std::string> numbers(int from, int to, std::string suffix = {}) {
    std::vector<std::string> out;
    for (int i = from; i <= to; ++i) {
        out.push_back(std::to_string(i) + suffix);
    }
    return out;
}

std::vector<CategoryDef> buildCategories() {
    std::vector<CategoryDef> cats;

    // ---------------------------------------------------------------------
    // Global
    // ---------------------------------------------------------------------
    {
        CategoryDef c;
        c.key = "global";
        c.name = "Global";
        c.desc = "Core timing, noclip, auto click, and level controls.";
        c.items = {
            tog("safe-mode", "Safe Mode", false, "Blocks noclip, timing, auto click, hitboxes, and level-complete cheats."),
            tog("noclip", "Noclip", false, "Pass through hazards and objects without dying."),
            tog("noclip-p1", "Noclip Player 1", true, "Let noclip protect player 1."),
            tog("noclip-p2", "Noclip Player 2", true, "Let noclip protect player 2."),
            tog("noclip-accuracy", "Noclip Accuracy", false, "Show noclip accuracy and blocked hit count."),
            tog("noclip-flash", "Noclip Flash", false, "Flash the screen when noclip blocks a hit."),
            tog("noclip-limit", "Noclip Accuracy Limit", false, "End the attempt when noclip accuracy drops below the limit."),
            tog("auto-safe-mode", "Auto Safe Mode", false, "Turn noclip off when noclip accuracy drops below the limit."),
            tog("ignore-damage", "Ignore Damage", false, "Ask the game to ignore damage for this level."),
            tog("auto-click", "Auto Click", false, "Hold jump automatically. Smart mode needs the floor."),
            tog("auto-restart", "Auto Restart", false, "Restart the attempt after a short delay when you die."),
            chc("speedhack", "Speedhack",
                {"0.25x", "0.5x", "0.75x", "1.0x", "1.25x", "1.5x", "1.75x", "2.0x", "2.5x", "3.0x", "4.0x"}, 3,
                "Change game speed. Works best with the Everything scope."),
            chc("speed-scope", "Speedhack Scope", {"Everything", "Gameplay Only"}, 0,
                "Choose where the speedhack multiplier is applied."),
            chc("tps", "Physics TPS", {"60", "90", "120", "180", "240", "360"}, 0,
                "Scale the delta time of gameplay physics."),
            chc("fps-target", "FPS Target", {"Default", "60", "90", "120", "144", "240", "480", "Unlimited"}, 0,
                "Set a frame limit. Default keeps the game's own frame interval."),
            chc("auto-click-cps", "Auto Click Rate", {"1", "2", "3", "4", "5", "6", "8", "10", "12", "15"}, 3,
                "Clicks per second used by Auto Click."),
            chc("auto-click-mode", "Auto Click Mode", {"Pulse", "Hold", "Smart"}, 0,
                "Pulse taps, Hold keeps jump down, Smart taps only on the floor."),
            chc("auto-restart-delay", "Auto Restart Delay", {"Instant", "0.25s", "0.5s", "1s", "2s"}, 0,
                "How long to wait before the automatic restart."),
            chc("noclip-limit-value", "Noclip Limit Accuracy", {"50%", "75%", "90%", "95%", "99%", "100%"}, 2,
                "Minimum noclip accuracy before Auto Safe Mode reacts."),
            act("restart-level", "Restart Level", "Reset the current level from the start.", true),
            act("exit-level", "Exit Level", "Leave the current level.", true),
            act("complete-level", "Complete Level", "Ask the game to finish the current level.", true),
            act("kill-player", "Kill Player", "Kill the player through the normal death handler.", true),
            act("toggle-pause", "Pause / Resume", "Pause the level, or resume it when paused."),
            act("disable-cheats", "Disable All Cheats", "Turn off noclip, auto click, auto restart and unsafe modes."),
            act("apply-noclip-preset", "Apply Noclip Preset", "Enable noclip, both players, accuracy and flash."),
        };
        cats.push_back(std::move(c));
    }

    // ---------------------------------------------------------------------
    // Player
    // ---------------------------------------------------------------------
    {
        CategoryDef c;
        c.key = "player";
        c.name = "Player";
        c.desc = "Player visibility, size, rotation, and colors.";
        c.items = {
            tog("hide-player", "Hide Player 1", false, "Hide player 1 from view."),
            tog("hide-player-2", "Hide Player 2", false, "Hide player 2 from view."),
            tog("random-color-attempt", "Random Colors Each Attempt", false, "Pick new colors every time an attempt restarts."),
            tog("random-color-level", "Random Colors Each Level", false, "Pick new colors when a level starts."),
            tog("random-icon-attempt", "Random Cube Each Attempt", false, "Pick a new cube icon on each restart."),
            tog("random-icon-level", "Random Cube Each Level", false, "Pick a new cube icon when a level starts."),
            tog("hide-wave-trail", "Hide Wave Trail", false, "Hide the wave trail on both players."),
            tog("hide-player-particles", "Hide Player Particles", false, "Hide the particle trail on both players."),
            chc("player-opacity", "Player Opacity", {"25%", "50%", "75%", "100%"}, 3,
                "Set how opaque the player icons are."),
            chc("player-scale", "Player Scale", {"50%", "75%", "100%", "125%", "150%", "200%"}, 2,
                "Change the visual size of both players."),
            chc("color-mode", "Icon Color Mode",
                {"Normal", "Ruby", "Gold", "White", "Cyan", "Magenta", "Emerald", "Rainbow", "Pulse", "Alternate"}, 0,
                "Recolor the player with a preset or an animated color mode."),
            chc("color-speed", "Color Cycle Speed", {"Slow", "Normal", "Fast", "Hyper"}, 1,
                "Speed of Rainbow, Pulse and Alternate color modes."),
            chc("rotation-mode", "Player Rotation", {"Normal", "Locked", "Upside Down", "90 Degrees", "-90 Degrees"}, 0,
                "Change or lock the visual rotation of the player."),
            act("apply-ruby-colors", "Apply Ruby Colors", "Switch the icon color mode to Ruby."),
            act("apply-gold-colors", "Apply Gold Colors", "Switch the icon color mode to Gold."),
            act("apply-rainbow-colors", "Apply Rainbow Colors", "Switch the icon color mode to Rainbow."),
            act("reset-player-colors", "Reset Player Colors", "Return to Normal colors and turn off random colors."),
            act("randomize-colors-now", "Randomize Colors Now", "Turn on random colors and pick a new pair right now."),
        };
        cats.push_back(std::move(c));
    }

    // ---------------------------------------------------------------------
    // Visual
    // ---------------------------------------------------------------------
    {
        CategoryDef c;
        c.key = "visual";
        c.name = "Visual";
        c.desc = "Gameplay visuals, hitbox drawing, and clean-scene options.";
        c.items = {
            tog("show-hitboxes", "Hitbox Overlay", false, "Ask the game to draw debug hitboxes."),
            tog("hitbox-trail", "Hitbox Trail", false, "Draw and record the player hitbox trail."),
            tog("long-hitbox-trail", "Long Hitbox Trail", false, "Keep a longer hitbox trail history."),
            tog("no-bg-effects", "Remove Background FX", false, "Hide background effects in the level."),
            tog("hide-ground", "Hide Ground", false, "Hide the ground visually. Collision stays active."),
            tog("hide-middleground", "Hide Middle Ground", false, "Hide the middle ground layer."),
            tog("hide-attempts", "Hide Attempts Text", false, "Hide the attempt counter drawn in the level."),
            tog("hide-progress", "Hide Progress Bar", false, "Hide the level progress bar."),
            tog("hide-info", "Hide Info Label", false, "Hide the level info label."),
            tog("no-gravity-effect", "No Gravity Effect", false, "Skip the gravity flip effect when gravity changes."),
            tog("no-glitter", "No Glitter", false, "Keep level glitter disabled."),
            tog("no-flip-art", "No Flip Art", false, "Skip the art flip effect when gravity flips."),
        };
        cats.push_back(std::move(c));
    }

    // ---------------------------------------------------------------------
    // Practice
    // ---------------------------------------------------------------------
    {
        CategoryDef c;
        c.key = "practice";
        c.name = "Practice";
        c.desc = "Checkpoints, practice starts, music, and practice-only helpers.";
        c.items = {
            tog("start-practice", "Start In Practice", false, "Enter practice mode when a level starts."),
            tog("auto-checkpoint", "Auto Checkpoints", false, "Create checkpoints on a timer while in practice."),
            tog("replace-checkpoints", "Replace Old Checkpoints", false, "Remove earlier checkpoints before creating a new one."),
            tog("checkpoint-on-death", "Checkpoint On Death", false, "Create a checkpoint at the respawn point in practice."),
            tog("practice-music", "Practice Music Sync", false, "Start the practice music when practice begins."),
            tog("practice-noclip", "Noclip In Practice Only", false, "Protect the player only while practice mode is on."),
            tog("practice-auto-click", "Auto Click Only In Practice", false, "Restrict Auto Click to practice mode."),
            tog("practice-auto-restart", "Auto Restart In Practice", false, "Restrict Auto Restart to practice mode."),
            chc("auto-checkpoint-interval", "Checkpoint Interval", {"0.5s", "1s", "2s", "5s", "10s"}, 2,
                "Time between automatic checkpoints."),
            act("toggle-practice", "Toggle Practice Mode", "Switch between normal and practice mode."),
            act("restart-from-start", "Restart From Start", "Reset the level from the very beginning."),
            act("restart-from-checkpoint", "Restart From Checkpoint", "Use the normal reset, which returns to the last checkpoint in practice."),
            act("create-checkpoint-now", "Create Checkpoint Now", "Create a practice checkpoint at the current position."),
            act("remove-checkpoints-now", "Remove All Checkpoints", "Remove every checkpoint in the current level."),
            act("toggle-practice-music-now", "Toggle Practice Music", "Call the game's practice music toggle."),
            act("reset-checkpoint-timer", "Reset Checkpoint Timer", "Restart the automatic checkpoint countdown."),
        };
        cats.push_back(std::move(c));
    }

    // ---------------------------------------------------------------------
    // Labels / HUD
    // ---------------------------------------------------------------------
    {
        CategoryDef c;
        c.key = "labels";
        c.name = "Labels";
        c.desc = "HUD widgets, live statistics, and HUD styling.";
        c.items = {
            tog("hud-enabled", "Show HUD Labels", true, "Master switch for the HUD."),
            tog("hud-fps", "Show FPS", true, "Current frames per second."),
            tog("hud-frame-time", "Show Frame Time", false, "Current frame time in milliseconds."),
            tog("hud-tps", "Show TPS", false, "Measured gameplay updates per second."),
            tog("hud-clock", "Show Clock", false, "Local system time."),
            tog("hud-session-time", "Show Session Time", false, "Time since Ruby Lite loaded."),
            tog("hud-level-name", "Show Level Name", true, "Name of the current level."),
            tog("hud-attempts", "Show Attempts", true, "Current attempt count."),
            tog("hud-progress", "Show Progress %", true, "Current level progress."),
            tog("hud-best", "Show Best %", false, "Saved normal-mode best percent."),
            tog("hud-noclip-accuracy", "Show Noclip Accuracy", false, "Live noclip accuracy percentage."),
            tog("hud-noclip-deaths", "Show Noclip Deaths", false, "Hits blocked by noclip."),
            tog("hud-cps", "Show CPS", false, "Clicks in the last second."),
            tog("hud-total-clicks", "Show Total Clicks", false, "Clicks counted this session."),
            tog("hud-replay-status", "Show Replay Status", false, "Shows REC, PLAY or IDLE."),
            tog("hud-replay-tick", "Show Replay Tick", false, "Current replay or recording tick."),
            tog("hud-speed", "Show Speed Multiplier", false, "Active speedhack multiplier."),
            tog("hud-practice", "Show Practice Mode", false, "Shows when practice mode is active."),
            tog("hud-checkpoints", "Show Checkpoint Count", false, "Checkpoints in the current attempt."),
            tog("hud-position", "Show Player Position", false, "Player 1 world coordinates."),
            tog("hud-velocity", "Show Player Velocity", false, "Player 1 vertical velocity."),
            tog("hud-noclip-state", "Show Noclip State", false, "Shows NOCLIP ON, OFF or ACTIVE."),
            tog("hud-bg", "HUD Glass Background", true, "Draw a rounded glass panel behind the HUD."),
            tog("hud-shadow", "HUD Text Shadow", true, "Draw a soft shadow behind HUD text."),
            tog("hud-accent", "HUD Accent Bar", true, "Draw the red accent bar on the HUD panel."),
            tog("hud-inline", "HUD Inline Row Layout", false, "Join every widget into one compact row."),
            chc("hud-size", "HUD Size", {"Small", "Normal", "Large"}, 1, "Scale all HUD text."),
            chc("hud-corner", "HUD Corner",
                {"Top Left", "Top Center", "Top Right", "Bottom Left", "Bottom Center", "Bottom Right"}, 0,
                "Place the HUD in a corner or along the top or bottom edge."),
            chc("hud-opacity", "HUD Opacity", {"50%", "70%", "85%", "100%"}, 2, "Opacity of the HUD panel."),
            chc("hud-clock-format", "Clock Format", {"24 Hour", "12 Hour"}, 0, "Clock format used by Show Clock."),
            act("hud-reset", "Reset HUD Layout", "Restore every HUD widget and style to its default."),
            act("hud-toggle", "Toggle HUD Now", "Turn the whole HUD on or off."),
        };
        cats.push_back(std::move(c));
    }

    // ---------------------------------------------------------------------
    // Replay
    // ---------------------------------------------------------------------
    {
        CategoryDef c;
        c.key = "replay";
        c.name = "Replay";
        c.desc = "A simple input recorder, player, and three saved slots.";
        c.items = {
            tog("replay-auto-record", "Auto Record On Start", false, "Start a fresh recording when a level starts."),
            tog("replay-auto-play", "Auto Play On Start", false, "Play the loaded replay when a level starts."),
            tog("replay-loop", "Loop Replay", false, "Restart playback from tick zero after a death."),
            tog("replay-record-p2", "Record Player 2 Inputs", false, "Also record and replay player 2 buttons."),
            tog("replay-stop-on-death", "Stop Replay On Death", true, "Stop playback on death unless Loop Replay restarts it."),
            tog("replay-auto-save-death", "Auto Save On Death", false, "Save the attempt to slot 1 before a recording restarts."),
            tog("replay-auto-save", "Auto Save Slot 1 On Stop", true, "Save the current recording to slot 1 when recording ends."),
            tog("replay-auto-load", "Auto Load Slot 1 On Start", false, "Load saved slot 1 when a level starts."),
            tog("replay-show-badge", "Show Replay Badge", true, "Show a small REC or PLAY badge on screen."),
            act("replay-record-toggle", "Toggle Recording", "Restart and record inputs, or stop and keep them."),
            act("replay-play-toggle", "Toggle Replay Playback", "Restart and play the current inputs, or stop playback."),
            act("replay-start-record", "Start Recording", "Restart the level, clear the input list, and record."),
            act("replay-start-play", "Play Current Replay", "Restart the level and play the inputs in memory."),
            act("replay-stop", "Stop Recording / Playback", "Stop any active recording or playback."),
            act("replay-clear", "Clear Current Replay", "Erase the inputs in memory.", true),
            act("replay-save-1", "Save To Slot 1", "Store the current input list in Geode save slot 1."),
            act("replay-load-1", "Load From Slot 1", "Load replay inputs from slot 1."),
            act("replay-save-2", "Save To Slot 2", "Store the current input list in Geode save slot 2."),
            act("replay-load-2", "Load From Slot 2", "Load replay inputs from slot 2."),
            act("replay-save-3", "Save To Slot 3", "Store the current input list in Geode save slot 3."),
            act("replay-load-3", "Load From Slot 3", "Load replay inputs from slot 3."),
            act("replay-delete-1", "Delete Slot 1", "Remove saved replay slot 1.", true),
            act("replay-delete-2", "Delete Slot 2", "Remove saved replay slot 2.", true),
            act("replay-delete-3", "Delete Slot 3", "Remove saved replay slot 3.", true),
            act("replay-summary", "Copy Replay Summary", "Copy event count, ticks and slot status to the clipboard."),
        };
        cats.push_back(std::move(c));
    }

    // ---------------------------------------------------------------------
    // Creator
    // ---------------------------------------------------------------------
    {
        CategoryDef c;
        c.key = "creator";
        c.name = "Creator";
        c.desc = "Level information widgets and clipboard helpers.";
        c.items = {
            tog("hud-level-id", "Show Level ID", false, "Show the current level ID in the HUD."),
            tog("hud-level-creator", "Show Level Creator", false, "Show the level creator name."),
            tog("hud-level-difficulty", "Show Difficulty", false, "Show the level difficulty value."),
            tog("hud-level-length", "Show Level Length", false, "Show the level length value."),
            tog("hud-level-stars", "Show Star Count", false, "Show the level star count."),
            tog("hud-level-coins", "Show Coin Count", false, "Show the level coin count."),
            tog("hud-song-id", "Show Song ID", false, "Show the level song ID."),
            tog("hud-object-count", "Show Object Count", false, "Show the level object count."),
            tog("hud-fps-graph", "Show FPS Graph", false, "Draw a small live FPS graph under the HUD."),
            act("copy-level-id", "Copy Level ID", "Copy the current level ID to the clipboard."),
            act("copy-level-name", "Copy Level Name", "Copy the current level name to the clipboard."),
            act("copy-level-stats", "Copy Level Stats", "Copy level name, ID, creator, progress and attempts."),
            act("copy-player-pos", "Copy Player Position", "Copy player 1 coordinates and velocity."),
            act("copy-session-stats", "Copy Session Stats", "Copy FPS, clicks, noclip accuracy and replay state."),
        };
        cats.push_back(std::move(c));
    }

    // ---------------------------------------------------------------------
    // Icon
    // ---------------------------------------------------------------------
    {
        CategoryDef c;
        c.key = "icon";
        c.name = "Icon";
        c.desc = "Icon hack for cubes, vehicles, colors, effects, and glow.";
        c.items = {
            tog("icon-hack-enabled", "Icon Hack Enabled", false, "Apply the icon choices below when a level or menu loads."),
            chc("icon-cube", "Cube Icon", numbers(1, 12), 0, "Cube icon ID 1 to 12."),
            chc("icon-ship", "Ship Icon", numbers(1, 8), 0, "Ship icon ID 1 to 8."),
            chc("icon-ball", "Ball Icon", numbers(1, 8), 0, "Ball icon ID 1 to 8."),
            chc("icon-ufo", "UFO Icon", numbers(1, 8), 0, "UFO icon ID 1 to 8."),
            chc("icon-wave", "Wave Icon", numbers(1, 8), 0, "Wave icon ID 1 to 8."),
            chc("icon-robot", "Robot Icon", numbers(1, 8), 0, "Robot icon ID 1 to 8."),
            chc("icon-spider", "Spider Icon", numbers(1, 8), 0, "Spider icon ID 1 to 8."),
            chc("icon-swing", "Swing Icon", numbers(1, 8), 0, "Swing icon ID 1 to 8."),
            chc("icon-color-1", "Primary Color", numbers(1, 12), 0, "Primary player color index."),
            chc("icon-color-2", "Secondary Color", numbers(1, 12), 4, "Secondary player color index."),
            chc("icon-death-effect", "Death Effect", numbers(1, 6), 0, "Death effect ID 1 to 6."),
            tog("icon-glow", "Player Glow", false, "Turn the player glow on with Icon Hack."),
            tog("live-icon-preview", "Live Cube Preview", false, "Apply the chosen cube icon to both players every frame."),
            act("icon-randomize", "Randomize Cube", "Pick a random cube icon from 1 to 12."),
            act("icon-randomize-all", "Randomize All Icons", "Randomize every vehicle, color and death effect."),
            act("icon-apply", "Apply Icon Hack Now", "Enable Icon Hack and apply the current choices."),
            act("icon-reset", "Restore Original Icons", "Turn Icon Hack off and restore your original icons."),
            act("icon-ruby-preset", "Apply Ruby Icon Preset", "Set cube 4, ruby colors, glow on, and enable Icon Hack."),
        };
        cats.push_back(std::move(c));
    }

    // ---------------------------------------------------------------------
    // Menu
    // ---------------------------------------------------------------------
    {
        CategoryDef c;
        c.key = "menu";
        c.name = "Ruby Lite";
        c.desc = "Theme, glass, animation, icon, search, and layout controls.";
        c.items = {
            tog("ui-soft-shadow", "Soft Panel Shadow", true, "Draw a soft shadow behind the main panel."),
            tog("ui-glass-rim", "Glass Rim Light", true, "Draw a bright rim around the glass panel."),
            tog("ui-accent-glow", "Accent Glow", true, "Draw a red glow around active controls."),
            tog("ui-tile-glow", "Enabled Tile Glow", true, "Highlight enabled tiles with a red rim."),
            tog("ui-liquid-sweep", "Liquid Sweep Highlight", true, "Animate a slow light sweep across the glass."),
            tog("ui-glass-noise", "Glass Noise", false, "Add fine glass grain to the main panel."),
            tog("ui-open-ring", "Open Ring Burst", true, "Play the liquid ring burst from the icon when opening."),
            tog("ui-open-bounce", "Open Scale Bounce", true, "Use a springy scale bounce for the opening."),
            tog("ui-smooth-anim", "Smooth Animations", true, "Animate open, close, and press feedback."),
            tog("ui-fade-backdrop", "Fade Backdrop", true, "Fade the dark backdrop in and out."),
            tog("ui-backdrop-close", "Close On Backdrop Tap", true, "Close the menu when you tap outside the panel."),
            tog("ui-category-dots", "Category Icons", false, "Draw a small red marker beside each category."),
            tog("ui-show-count", "Show Feature Count", false, "Show counts on categories, sidebar and footer."),
            tog("ui-version-pill", "Show Version Pill", false, "Show the version pill beside the title."),
            tog("ui-scrollbar", "Show Scrollbar", true, "Draw the scrollbar in the tile area."),
            tog("ui-desktop-icon", "Show Icon On Desktop", false, "Also show the floating ruby icon on PC."),
            tog("ui-lock-icon", "Lock Icon Position", false, "Stop the floating ruby icon from being dragged."),
            tog("ui-snap-icon", "Snap Icon To Edges", true, "Snap the floating icon to the nearest screen edge."),
            tog("ui-icon-pulse", "Icon Press Pulse", true, "Pulse the floating icon when pressed."),
            tog("ui-icon-float", "Icon Idle Float", true, "Make the floating icon bob gently."),
            tog("ui-icon-halo", "Icon Glass Halo", true, "Draw a soft red halo behind the floating icon."),
            tog("ui-icon-sparkle", "Icon Sparkles", true, "Draw three small orbiting sparkles around the icon."),
            tog("ui-tab-hint", "Show Keybind Hint", true, "Show the keybind and drag hint in the panel footer."),
            tog("ui-search-bar", "Show Search Bar", true, "Show the feature search field in the header."),
            tog("ui-remember-category", "Remember Last Category", true, "Reopen the menu on the last category you used."),
            tog("ui-remember-scroll", "Remember Scroll Position", false, "Keep the scroll offset for each category."),
            tog("ui-reset-scroll", "Reset Scroll On Tab Switch", true, "Start at the top when you switch category."),
            tog("ui-scope-search", "Search Current Category Only", false, "Limit search results to the selected category."),
            tog("ui-enabled-filter", "Start With Enabled Filter", false, "Open the menu with the Enabled Only filter turned on."),
            tog("ui-sort-enabled", "Sort Enabled First", false, "Show enabled toggles and changed choices first."),
            tog("ui-confirm-actions", "Confirm Dangerous Actions", true, "Ask for a second tap on dangerous actions."),
            chc("ui-theme", "Accent Theme", {"Ruby", "Crimson", "Rose", "Ember", "Neon", "Blood"}, 0,
                "Change the main red accent palette."),
            chc("ui-backdrop-dim", "Backdrop Dim", {"20%", "35%", "50%", "65%", "80%"}, 1, "Darkness of the backdrop."),
            chc("ui-panel-opacity", "Panel Opacity", {"55%", "70%", "82%", "92%", "100%"}, 2, "Glass panel opacity."),
            chc("ui-scale", "Panel Scale", {"80%", "90%", "100%", "110%", "120%"}, 2, "Overall UI scale."),
            chc("ui-corner", "Corner Style", {"Sharp", "Soft", "Rounded", "Pill"}, 2, "Corner radius of the panel and tiles."),
            chc("ui-anim-speed", "Animation Speed", {"Instant", "Fast", "Normal", "Relaxed"}, 2, "Speed of the open and close animation."),
            chc("ui-icon-size", "Icon Size", {"60 px", "72 px", "84 px", "96 px", "108 px"}, 2, "Size of the floating ruby icon."),
            chc("ui-icon-opacity", "Icon Opacity", {"55%", "70%", "85%", "100%"}, 2, "Opacity of the floating ruby icon."),
            chc("ui-row-density", "Row Density", {"Cozy", "Comfortable", "Compact"}, 1, "Height of the feature tiles."),
            chc("ui-glass-tint", "Glass Tint", {"10%", "20%", "30%", "40%"}, 1, "Amount of red tint in the glass."),
            chc("ui-accent-intensity", "Accent Intensity", {"Soft", "Balanced", "Vivid"}, 1, "Strength of red accent colors."),
            chc("ui-open-anim", "Open Animation", {"Liquid", "Zoom", "Slide", "Fade"}, 0, "Style of the menu opening animation."),
            chc("ui-icon-corner", "Default Icon Corner", {"Auto", "Top Right", "Top Left", "Bottom Right", "Bottom Left"}, 0,
                "Default position of the floating icon. Dragging overrides it."),
            chc("ui-columns", "Tile Columns", {"Auto", "1 Column", "2 Columns"}, 0, "Number of tile columns inside the panel."),
            act("ui-center-icon", "Reset Icon Position", "Move the floating icon back to its default corner."),
            act("ui-reset-theme", "Reset Theme", "Restore the default Ruby glass theme and shape."),
            act("ui-reset-layout", "Reset Layout", "Restore the default panel scale, columns, density and icon size."),
            act("ui-reset-all", "Reset All Menu Settings", "Restore every setting in the Menu tab to its default.", true),
            act("ui-close-menu", "Close Menu", "Close the Ruby Lite panel."),
        };
        cats.push_back(std::move(c));
    }

    return cats;
}

} // namespace

std::vector<CategoryDef> const& categories() {
    static std::vector<CategoryDef> cats = buildCategories();
    return cats;
}

size_t featureCount() {
    size_t total = 0;
    for (auto const& cat : categories()) {
        total += cat.items.size();
    }
    return total;
}

FeatureDef const* findFeature(std::string_view key) {
    for (auto const& cat : categories()) {
        for (auto const& item : cat.items) {
            if (item.key == key) {
                return &item;
            }
        }
    }
    return nullptr;
}

} // namespace Ruby
