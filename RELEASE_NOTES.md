# Ruby Lite v1.1.0

Ruby Lite is a red liquid-glass mod menu for Geometry Dash 2.2091 on Geode 6.1.0.

## Highlights

- **Redesigned menu UI:** clean glass panel with the classic large-tile layout. Big, readable labels, rounded tiles, a large Ruby Lite logo in the header, and a bright ruby fill on enabled options.
- **Larger floating icon:** the ruby icon now defaults to 84 with sizes from 60 to 108. It draws at the real texture size and scales with screen density, so it keeps the same relative size on high-resolution phones. The header shows the icon at full size.
- **Red glass theme:** light ruby-tinted glass panel, white glass tiles, and bright red accents. The last category is named Ruby Lite.
- **PC:** press **Tab** to open or close the menu. The keybind can be changed in Geode mod settings, and the footer shows your keybind.
- **Mobile:** tap the floating ruby glass icon to open the menu. Drag the icon to move it; edge snapping is on by default.
- **212 menu entries** across Global, Player, Visual, Practice, Labels, Replay, Creator, Icon, and Ruby Lite.
- **Replay tools:** record and play inputs, loop, auto-record, auto-play, and three saved slots.
- **Icon hack:** cube, ship, ball, UFO, wave, robot, spider, swing, colors, death effect, glow, randomizer, and restore.
- **HUD widgets:** FPS, TPS, clock, level info, progress, attempts, CPS, noclip accuracy, replay status, and more.
- **Builds:** Windows, Android 32-bit, and Android 64-bit in one `.geode`.

## Fixes and reliability

- The Liquid opening animation now grows from the icon center and folds back into the icon when closing. The ring burst matches the real icon position.
- The Fade opening style now does a real fade from a dark veil.
- FPS Target has a **Default** option and no longer caps the game to 60 FPS on first install. Old saved FPS values migrate automatically.
- Player Scale and Player Opacity at their default values no longer override the game's own size and alpha effects.
- Icon Hack updates the active player's cube, vehicle, color, and glow immediately.
- Manual replay record and playback restart the level from the start so inputs stay in sync.
- Noclip Accuracy Limit ends the attempt at the limit; Auto Safe Mode also switches noclip off.
- The PC footer hint follows your actual open-menu keybind.

## Install

1. Install Geode 6.1.0 or newer for Geometry Dash 2.2091.
2. Download `comblickdev.ruby-lite.geode` from this release.
3. Open the file with Geode, or place it in the Geode mods folder.
4. Restart Geometry Dash.

## Notes

- Use cheat options at your own risk. Some options change game timing or icons and are meant for fun and practice.
- Replay input playback is a simple input macro. It does not modify the level or save data.
- Disable Safe Mode in the Global tab to use cheat options.
