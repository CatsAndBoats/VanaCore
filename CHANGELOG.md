# Changelog

What's new in each VanaCore release. A release's notes on GitHub are its section here, headed by its version, under New, Changed, Fixed and Misc: write the next version's section before its release.

## 0.9.120

### Fixed
- Key binds on a keyboard that isn't a US one should now be on the same keys as in Ashita and Windower. Both know a key by where it is on the keyboard, and name it as a US keyboard does; VanaCore went by the character the layout gives it, so a bind on ; or [ ran from another key, or from none. Every bind now goes by the key's place: boot.txt's (those brought over from Ashita or Windower with them), addons' and plugins', and the keybinds window's. Binds an older VanaCore saved in the keybinds window are renamed once, at the next start, and stay on the keys they were on, but for one that changed a bind boot.txt or an addon makes, which goes where that one goes. A key set inside an addon's own settings isn't renamed. The keybinds window shows each key as the player's own keyboard prints it, and addons can ask for that with vana.binds.printed. The table of vana.binds is made in a function of its own. (src/core/binds.cpp, binds.hpp, binds_places.h (new), addons.cpp, lua_api.cpp, VanaCore.Core.vcxproj, addons/vanacore/keybinds/keybinds.lua, apiexplorer/reference.lua, docs/reference.md, docs/addons/09-input.md, 15-api-reference.md)

## 0.9.119

### Fixed
- Sage 2.0.0 should load again. One of its functions captures 60 outside variables, as many as Windower's Lua allows, and LuaJIT allows the same 60. VanaCore turns Windower's compiled Lua into source that LuaJIT can load, and the helpers that source calls were one captured variable more, so the file was refused with "has more than 60 upvalues". A file with such a function now gets the helpers through a variable it already captures. A call or a joined text with very many parts, which Windower's Lua takes and LuaJIT ran out of room for, loads too. (src/core/lua/compat/lua51.lua, tools/luatest/lua51_test.lua, docs/windower-api.md)
- Casting Bind and Sleep with the Shortcuts addon should work again: //bind, //bind <t>, /bind <t> and //sleep go to the addons and plugins first. VanaCore took every /bind and /sleep for its own key bind and wait before an addon saw the line, so the spell was never cast. Windower makes bind a key bind only with two or more words after it, and has no sleep of its own. VanaCore now does the same: a bind with no key and command to bind, or a sleep, runs as VanaCore's own only when nothing else took it, and one of Windower's aliases for either word runs too. A bind with a key and a command is as it was, and so is /sleep <seconds> in a script or a bind. (src/core/binds.cpp, binds.hpp, addons.cpp, aliases.cpp, docs/reference.md)
- Starting several PlayOnlines at once should no longer empty PlayOnline's list of saved accounts. PlayOnline was made to run one copy at a time: it opens its login file (usr\all\login_w.bin) so that no other copy can read it while one writes, and takes any failure to open it as no file at all, making a new, empty one in its place. When the other copy still had the file, only that window's list was empty and came back at the next start; when it had just let go, every saved login was gone. Each PlayOnline now waits for the other to be done with the file, up to 3 seconds, and never writes over a login file that was there but couldn't be read. The same goes for noramim.bin, the key the logins are written with. The log says when a copy had to wait. (src/core/pollist.cpp and pollist.hpp (new), polviewer.cpp, VanaCore.Core.vcxproj, docs/reference.md)

## 0.9.118

### Changed
- **Lufaise Meadows:** The whole sea now uses VanaCore's water out to the horizon, at a slightly lower frame rate when you look out to sea.
- **Rivers and Lakes:** VanaCore's water now covers whole rivers, ponds and lakes in Lufaise Meadows, Misareaux Coast, East Sarutabaruta, Caedarva Mire and Giddeus.
- **DirectX 12:** If your graphics card keeps stopping, the game now carries on in DirectX 11 instead of closing. You can switch back later (Vana > Graphics > Display).
- **Presets:** Importing a preset now tells you when it's ready to load, and no longer moves your addon windows unless you ask it to (Vana > Presets).
- **Mog House Trains:** Your camera can now stay inside the tunnels instead of going through their walls, on maps that support it.
- **VanaCore App:** You can now switch off every DAT mod at once if one of them crashes your game (Settings > Addons).

### Fixed
- **Settling Snow:** Snow should no longer lie on the rivers, ponds and lakes of Lufaise Meadows, Misareaux Coast and East Sarutabaruta.
- **Settling Snow:** Snow on banks and cliffs beside water should no longer stop in square or smeared edges.
- **Water:** You should no longer see square holes showing the sky in the bed of the river in Lufaise Meadows.
- **Boats, Airships and Trains:** The land going past should no longer flicker on boats, airships and private server trains with DLSS or FSR on.
- **Mass Grass:** Patches of grass should no longer vanish for a minute and then grow back in places like Sel Phiner.
- **Lamp and Spell Lights:** Shadows in their light should no longer be drawn from characters or gear that have already gone.
- **Private Servers:** With XI Loader Version on Auto, servers that need a newer version should no longer refuse your login.
- **VanaCore App:** Save and Cancel should now work when you edit a server you've already added (Servers > Config).

## 0.9.117

### New
- **Player Light:** You can now have the light around your character outdoors by day, with its own strength for day and night (Vana > Graphics > Lighting > Player light).
- **Addons:** Addon makers can now show a live picture of a character in their own windows, with an example in /api.

### Changed
- **Player Light:** "Enable during the day" starts off, so tick it if you already use the light by day.
- **DAT Mods:** Your downloaded mods now show as cards with their picture, name and author, and you can open VanaStore from there (Vana > Mods > DAT Mods).

### Fixed
- **Zone Lines:** You should no longer see the town's zone lines inside your Mog House.
- **Lufaise Meadows:** Fallen leaves on the lagoon should no longer show as bright squares on the water.

## 0.9.116

### Changed
- **Stone Relief:** You can now turn it on or off while you play, with no need to restart the game.
- **Performance:** The game should now run a little smoother, especially with lots of addons loaded or Bloom, God Rays and shadows on.
- **Addons:** Plugins and addons made only for CatsEyeXI are no longer forced on when you play on other servers or retail.

### Fixed
- **Windower Addon: GearSwap:** Replies to commands such as /gs disable head should now show in the chat log.
- **Windower Addon: MountRoulette:** /mr should no longer do nothing after you log in or zone.
- **Plugins at startup:** A plugin you load with /plugin load should now load at every start.
- **VanaCore App:** Opening the App should no longer switch off plugins and addons you had set to load at startup.
- **Settling Snow:** Snow on cliffs should no longer come and go as you move closer or turn the camera.
- **Settling Snow:** Snow should no longer lie on the water of the lagoon in Lufaise Meadows.
- **True Sky:** You should no longer see a see-through square hanging in the sky when it's cloudy or windy.
- **Mass Grass:** Grass should no longer keep vanishing and growing back in very large grassy areas.
- **Boats:** The land around you should no longer flash while you ride a private server's own boats.
- **Lower Jeuno:** The round hall under the skylight should no longer be far brighter and more orange than the street outside.
- **Zone Lighting:** A zone's saved lighting should no longer go missing or follow you into the next zone.
- **Zone Lighting:** The game should no longer hitch when you enter a zone that has saved lighting.
- **Stability:** The game should no longer crash or lose its effects when your graphics card is overloaded or low on memory.
- **Settings:** The game should no longer freeze for a moment when another program is using your settings file.
- **Settings:** A full disk should no longer damage your settings file, and accented and Japanese text should now save correctly.

## 0.9.115

### Fixed
- Presets now save and load every setting, but for a short list of what isn't a preset's: the True Font and Text Shadow switches, the buttons' own look, the camera, the damage numbers, zone names and lines, the loading screen and the Client and Addons pages are in them, which they weren't.

## 0.9.114

### Changed
- The Link List in the Linkshell menu is drawn in True Font as the /sea results are: each member's jobs, levels, race, rank, name and area are whole words in your font, in columns as wide as the font needs. It follows the search results' font, in /vana > Game Options > Windows > Search Pages, which is the titles' font until it's set.

### Fixed
- Settings changed just before the game is closed should no longer be lost when another program has the settings file at that moment: the last save is tried for a second and a half more. While you play, if your settings can't be saved for some 15 seconds, the chat log says so once, with the file's name.
- A preset that couldn't be loaded no longer counts as the one loaded, so Auto save can't write the settings of the one before over it. The chat log says that it wasn't loaded and to try again. The same goes for Vanilla UI and the graphics qualities.
- Importing addons from another PC, or copying addon settings from one character to another, no longer loses settings: the other characters' settings for a Windower addon are kept, and a file is replaced only once its backup is saved. Files of an addon that won't unload are left as they were, and the message names the addons.
- Addons asking for the whole of the linkshell list or a /sea's results (vana.gameui.window(name).all_players) should no longer get an empty table. Each line of the game's list has its columns' colours at +8 and their values at +0x28, and the colour was read as the player, so every line was passed over. The line's draw is now found by where it takes the value itself, a place that matches in CatsEyeXI's client and retail's (src\core\gamewin_players.h, docs\addons\07-game-interface.md, docs\ffximain-offsets.md, docs\html\index.html)

## 0.9.113

### New
- The free camera's window (/freecam) is simpler: one list down its left has VanaCam, View, Effects, Settings and Help, and the Sequencer and Save / Load are gone. The new VanaCam page says what VanaCam adds and has a button that opens VanaStore on it, or its web page where there is no VanaStore, or VanaCam itself where it's installed.

### Changed
- A light saber an addon asks for with vana.world.saber can have another length, width and glow in each hand, and be drawn in one hand and put away in the other. length2, width2, strength2 and lit2 are the other hand's, as color2, hilt2 and shape2 already were. Left out, it has the main hand's, so every addon's light sabers look as they did.
- A weapon trail an addon asks for with vana.world.trail is now as long as the weapon that leaves it, for every kind of weapon, and a trail or a glow can be on only part of a weapon. The trail took every weapon to reach 1.1 yalms from the hand, which only swords do: a great axe's went well past its head and a one-hand axe's was twice as long as the axe.
- The Screenshot key button in /keybinds binds Print Screen to plain /screenshot, so the picture has VanaCore's and addons' windows in it. With a boot script brought over from Ashita, which has /bind SYSRQ /screenshot hide, the button put that same bind back, and /vana and addon windows were left out of the picture. It took any /screenshot command in the boot script as the one to go back to. Now only a plain one counts; otherwise the button saves /bind printscreen /screenshot in scripts\keybinds.txt, which runs after the boot script, so it stays at the next start (addons\vanacore\keybinds\keybinds.lua, docs\reference.md)

### Fixed
- Drop-down lists and menus in VanaCore's own addons should no longer open empty, with only a faint dark box where the list should be: VanaGlow's after importing a preset that carries addon window positions, and any of them after /vana reset ui.

## 0.9.112

### New
- A preset can hold the game's own Config settings, and an exported one the addons you have loaded with your settings for them, so a whole setup can go from one install to another. FFXI Config is a new tick when saving a preset, off by default: text colours, windows, camera and the rest of the game's Config menu, set for the character logged in when the preset is loaded. One from a version of the game with other options is left alone, and says so.

### Changed
- A Title Screen page in /vana > Game Options, with everything for the title screen on it: Sharp Title Buttons, Animated Title Art and Title Screen Snow, which were in Client > Characters, and the title buttons' font with its shadow, which was in True Font. A preview of the buttons is at the top. The settings' keys are the same, so what a player has set stays.
- Addons can read and set what the game's own Config menu sets for the character: vana.game.options() gives each option's number and value, and vana.game.set_options(list) sets them the way the Config menu does, for the game to save at logout. They're the ones the game keeps in the character's cnf.dat; the game's shadows, which VanaCore holds, and the file's own layout marks are left out. Both give nil until a character is logged in, as the character's own config loads over them otherwise (src\core\game_config.cpp, src\core\game_config.hpp, src\core\lua_api_options.h, src\core\lua_api.cpp, src\core\VanaCore.Core.vcxproj, addons\vanacore\apiexplorer\reference.lua, docs\addons\15-api-reference.md)

### Fixed
- A brazier's fire should no longer have a bright, hard-edged diamond standing round it, as in North Gustaberg. The diamond was the fire's heat haze, a copy of the picture behind it laid back a little bent and blended away to nothing at its corners. A zone's fire can write that shape into the depth, which a spell's haze never does, and one that does doesn't end the world's scene as other effects do. Drawn before the flames, its whole diamond was in the depth when VanaCore's effects ran, and Fire Light lit the ground seen through it as if it stood at the fire. A haze is no surface, so its depth isn't written now, with [graphics] effects.grab on or off (src\gfx\d3d8_grab.h)
- A controller picked by name in /vana > Client > Gamepads should no longer be mixed up with another one when it connects after the game starts and another Xbox-type controller is already plugged in. The game asks XInput for the slot it counted to in its controller search, up to the picked controller, and starts that count again only when its gamepad settings change. While the picked controller isn't there it searches again every 90 frames, and each search counted the other controller once more, so the picked one was read from a slot that wasn't its own once it connected. The count now starts again before every search the game makes; a client whose search code isn't the one known is left as it is (src\core\input_xinput.hpp, src\core\input.cpp)
- Loading a preset no longer freezes the game: one that took 15 to 24 seconds should take about a second. The Low, Medium, High and Max quality presets and Vanilla UI are the same. Each of a preset's 1,400 or so settings was a read and a write of the whole settings file, some 10 ms each, with the game waiting; now they're one write, the loaded preset's name with them, so the graphics settings are applied once after it, not twice. The save to the settings file 3 seconds later read the file's lines again for every setting too, half a second's hitch, and reads them once now. The files come out the same, byte for byte. Addons have it as vana.config.set_all(list) (src\core\ini.cpp, src\core\lua_confighold.cpp, src\core\lua_confighold.hpp, src\core\lua_api.cpp, src\core\test\settings_test.cpp, addons\vanacore\vana\vana.lua, addons\vanacore\apiexplorer\reference.lua, docs\addons\08-settings-and-files.md, docs\addons\15-api-reference.md, docs\reference.md)
- Clicks on the world, the right button's camera turn included, should no longer stop working for the rest of the session after a file picker or message box has closed over the game, as when a preset is imported from a file. The game is kept from the mouse for half a second after such a window closes, and until every button is up, so the double click that closed it doesn't click the game. That wait was only looked at as a button was pressed, when one is always down, so it never ended and every press after it was dropped; VanaCore's own windows went on working. It's looked at each frame now and ends by itself (src\core\input.cpp, src\core\input.hpp, src\core\overlay.cpp)
- The trade window with an NPC shows its item squares again with Item Square set to Hidden ([client] items.slot=hide). Hidden squares leave an outline in the windows where things go into empty slots, but handing items to an NPC is a window of its own ("handover", laid out as "trade" is) that wasn't on that list, so its empty slots were blank. The other side of a player's trade ("gift"), a third delivery box window ("post"), the Automaton's attachments and Monstrosity's instincts were left out the same way, and are on it now.

## 0.9.111

### New
- Fishing rumbles the controller, on PlayStation pads too, and a new Custom Rumble list rumbles it for the events you pick (issue #113).

### Changed
- The default font can be used everywhere: Use default font everywhere, on Game Options > True Font ([client] truefont.everywhere, off by default), draws every text in the default font, the nameplates, damage numbers, item count, title screen buttons and zone names with the menus and chat. A font picked for one area while it's on, or an area switched off, goes over it, and the Fonts heading says so. Each area's own switch and font are neither used nor changed meanwhile, so turning it off gives back the fonts there were: what's picked while it's on is kept apart, as everywhere.<key>. Sizes, bold, italic, capitals, outlines and shadows stay each area's own. The FPS counter and addons' windows keep their fonts. The tooltips' parts are read in a file of their own now, so chatfont.cpp stays within the lint's length (src\core\fonteverywhere.hpp, src\core\chatfont.cpp, src\core\chatfont_tips.h, src\core\chatfont_title.h, src\core\graphics.cpp, src\core\graphics_names.h, src\core\itemcount.cpp, src\core\targetwin.cpp, src\core\VanaCore.Core.vcxproj, addons\vanacore\vana\data.lua, addons\vanacore\vana\vana.lua, addons\vanacore\vana\zonename.lua, vanacore.example.ini, docs\reference.md)

## 0.9.110

### New
- An addon or plugin package can be installed into another VanaCore on the PC: a pencil after Into, in the install window and in the game's own prompt, picks its folder. A package was only ever offered to the VanaCore started last. The one picked is asked about instead: whether the addon is there already and whether that VanaCore is new enough, and a game running from it asks there. Load at every start goes in the boot script its next game runs, a private server's where one is picked in the VanaCore App. For addons, vana.addons.package_into is the folder dialog, and package_info and package_install take into (src\core\addonpkg_elsewhere.cpp, addonpkg_elsewhere.hpp, addonpkg.cpp, addonpkg_lua.cpp, addonpkg_win.cpp, VanaCore.Core.vcxproj, addons\vanacore\vana\install.lua, addons\vanacore\apiexplorer\reference.lua, docs\addons\15-api-reference.md, docs\reference.md)

### Changed
- Addons can read the whole of the linkshell list or a /sea's results, not only the players on screen: vana.gameui.window(name).all_players, each with their jobs and the zone they're in. The game keeps every player the server sent and draws the ten or so it's scrolled to, so the list is read where the game keeps it; nothing is pressed, scrolled or asked of the server. A watch hears 'change' as more of a long list comes in (src\core\gamewin.cpp, gamewin.hpp, gamewin_players.h, lua_gamewin.cpp, addons\vanacore\apiexplorer\reference.lua, docs\addons\07-game-interface.md, docs\addons\15-api-reference.md, docs\ffximain-offsets.md, docs\reference.md)
- The VanaCore App's Addons tab has a search box, which finds addons and plugins by name as you type, and a button that lists only the active ones. A pencil opens the server's boot script, in place of the button with its name, and the folder button opens the addons folder. An addon switched off while only the active ones are listed stays until the list is next made, so it can be switched back on (app\dll\home_addons.cpp, home_servers.cpp, home.cpp, home.h, app\shared\ui.h, app\res\make_symbols.py, symbols.ttf, app\README.md, docs\reference.md)
- Menu options that can't be used right now ("Use" on an item that can't be used, "Invite" with no one to invite) have grey labels in every menu, where the game's are blue. The menus' files hold a second sprite of most labels for this, its letters' corners coloured blue, so the colour is changed there, once each time the game loads its menus. They stay grey under the cursor and whatever the labels' colours are set to. There is no setting (src\core\greylabels.cpp, greylabels.hpp, buttons.cpp, overlay.cpp, VanaCore.Core.vcxproj, docs\reference.md)

### Fixed
- The title screen buttons' and the soft shadows' code passes the lint again, with nothing drawn differently: two functions took more parameters than the limit and now take a picture as one, and two structs had members with no starting value (src\core\chatfont.hpp, chatfont_whole.h, titlebuttons.cpp, titlebuttons_sample.h)
- Installing an addon or plugin should no longer fail with error 5 as it's put in place. The folder is renamed right after it's unpacked, and Windows moves no folder while another program, such as a virus scanner or its own search, has a file in it open: the move is now tried again for up to 3 seconds (src\core\addonpkg.cpp)
- The train on the monorail's test ride should no longer brighten and dim as the camera turns. The lamplight painted on a station's floors and walls was taken for a glowing effect, so a whole platform lit the train beside it, and only while the camera had the platform in the picture. Those sheets give no light of their own now; flames, lamps and halos still do. No other zone changes (src\gfx\d3d8_casters.h, src\gfx\d3d8.c, src\gfx\gfx.h, src\gfx\gfx_d3d12.c, src\gfx\test\d3d8_test.c, src\gfx\test\d3d8_test_ride.h, docs\reference.md)
- Land and islands beside the monorail's test ride should be in the water's reflections from the start, where they came in late and all at once. How far off a piece was went by its first vertex alone, and a ride's land is one piece some 680 yalms long: it was left out until the train came near that one corner. It goes by the whole piece now, whose bounds are found from every vertex and kept, so its edge no longer drops out of the reflections or the sun's shadows either (src\gfx\gfx_sun_ball.h, src\gfx\gfx_d3d12_mirror.h, src\gfx\gfx_d3d11_mirror.h, src\gfx\test\d3d8_test_ride.h)
- Snow, and any other weather whose sky is borrowed from another zone, should no longer leave a flat purple band between the sky and the sea, as in Lower Jeuno at night with True Sky or its clouds off. The game clears the screen to the colour of its own weather's horizon, so the gap from there to the sea's far edge is never seen; under a borrowed sky that colour is another one, and nothing was drawn over it. The borrowed sky's horizon colour now goes on below the horizon, and comes in with the rest of it. A zone's own sky is drawn as before (src\gfx\sky.c)
- Plugins that have to be in before the game's own code can now be loaded: Ashita's POL plugins (its polplugins folder), the same DLLs. They go in plugins\preboot\ and are switched on in the settings file, [preboot] <name>=1, with [preboot.args] <name>=<arguments>; none is on by default. scripts\boot.txt's plugins come in once the game is already up, too late for a change to how it starts. They get commands, plugin events, and the scene and Present events, one that crashes isn't called again, and the log says what loaded or why it didn't. Ashita's own sandbox and pivot are passed over: VanaCore does what they do. One that makes the bags bigger says where it moved the item table (its export expGetItemTable), and IInventory, vana.game.container and Windower's get_items read every slot there; Windower's native plugins keep 80 a bag (src\core\compat\ashita\preboot.cpp, preboot.hpp, backend.hpp, core.cpp, host.cpp, memory.cpp, src\core\compat\windower\state.cpp, src\core\dllmain.cpp, src\core\folders_make.h, src\core\lua_api.cpp, src\core\VanaCore.Core.vcxproj, vanacore.example.ini, docs\reference.md)
- Trees on the monorail's test ride should no longer lose their leaves or show the sky, fog and hills through them. The game blends a ride's trees with no depth of their own, so whatever reads the depth took a leaf for what stood behind it, and land drawn after a far tree went over it: each is now put into the scene's depth too where its picture is solid. A stretch of trees, as wide and flat as a cloud layer, was also taken for the game's clouds and left out under True Sky; a ride's trees no longer are. No other zone changes (src\gfx\d3d8_ride_trees.h, src\gfx\d3d8.c, src\gfx\d3d8_casters.h, src\gfx\d3d8_ride_sky.h, src\gfx\d3d8_skyhook.h, src\gfx\VanaCore.Gfx.vcxproj, src\gfx\test\d3d8_test.c, src\gfx\test\d3d8_test_ride.h, docs\reference.md)
- Crash dumps are no longer empty when the game has run out of memory. Writing one needs memory of its own, so a game with none left wrote a file of 0 bytes: 32 MB of address space is now kept back for it from the start, a smaller dump is written where the whole one can't be, and no empty file is left. The log says how much of the game's address space was free at a crash and the largest free block. An error nothing could handle (the C runtime's "Runtime Error!" box) gets the same report and dump: it went past every crash handler, and the log just stopped (src\core\crash.cpp, docs\reference.md)
- Long sessions at 3840x2160 with True Font chat should no longer run the game out of memory and crash. The pictures of chat lines and their soft shadows were kept by number alone, 512 of each, whatever their size: one long line at that size is a 2048x128 texture and its image, and its shadow as much again, so a busy chat filled the game's 4 GB in under an hour, and it then crashed wherever it next asked for memory (at zone-in, at /map, in VanaCore). 3000 lines held 2.1 GB in a test program, and 163 MB now. A cache keeps every picture being drawn, and at most 32 MB of those that aren't, the least lately drawn let go first and made again when they're next drawn; a place used again for a shorter text no longer keeps the longest one's texture. A text there's no memory for isn't drawn that frame, where it ended the game (src\core\textcache.hpp, src\core\text.cpp, src\core\text.hpp)

## 0.9.109

### Changed
- The sky on the monorail's test ride should turn with the land, not with the camera. The game draws an effect with no view, the camera's turn in its world matrix, and the land's turn was read off that matrix as it was, so True Sky went round as the camera did and was often under the ground. The camera's turn is now taken out first, from the view the game sets each frame, and only pieces as big as the land's have a say. No other zone changes (src\gfx\d3d8_ride_sky.h, src\gfx\d3d8_ride_view.h, src\gfx\d3d8_casters.h, src\gfx\d3d8_skyhook.h, src\gfx\d3d8.c, src\gfx\sky.c, src\gfx\test\d3d8_test_ride.h)
- The CatsEyeXI title screen's picture now moves: it floats and turns a little with the mouse, its crystal, cracks and eyes glow, and a shine crosses the letters. It's drawn by VanaCore in place of the game's own, in its true shape. Any other title picture is left as it is, and the game's own shows wherever VanaCore's can't be drawn (Client > Characters > Animated Title Art, [client] title.art).
- Addons and plugins made for VanaCore now install into VanaCore's folders, from a .vcaddon file or from VanaStore, whatever the site lists them as. An addon the site listed for Ashita went to addons\ashita even with an addon.json that says it's VanaCore's, and players had to move it by hand. The package's own manifest is asked first: an addon.json puts it in addons\vanacore, a plugin.json with "kind": "vanacore" puts the plugin in plugins\vanacore, and only without either is it worked out from the files, as before.

### Fixed
- VanaCore's water should no longer come and go over the snow valley on the monorail's test ride. A place out of its turn waits far off to the side, and the game still draws its sea there when the camera looks that way: that sheet was taken for the ride's sea. Only a sheet the camera is over or near counts now (src\gfx\d3d8_water_ride.h, src\gfx\test\d3d8_test_ride.h)
- Each account now keeps its own addon and plugin positions, so moving or scaling one on one account no longer moves it on another. A game started with an account's settings file (vanacore.<id>.ini) has its own copy of the two files positions are kept in, config\layout.<id>.json and config\imgui.<id>.ini, made from the shared layout.json and imgui.ini the first time it starts, so every account begins with what it had. A game started with vanacore.ini keeps the shared files. Keep Addon Positions for this Account stays off by default, and now also holds an addon to one place whichever of the account's characters is played.

## 0.9.108

### Changed
- The monorail's test ride now has sun shadows, VanaCore's water and a sky that turns with it. The train stands still there and the land, track, tunnels and trees slide past it as effects, which cast no shadow, had the water's waves standing still beside the train and drawn over the trees and glass, and left the clouds and sun going round with the train on a curve or a climb. In the zones of sun.moving.zones that scenery now casts as it moves (Enable Monorail Shadows, sun.moving), the sea's waves go past with it and lie under what's in front, and the sky, sun, moon, stars and shadows turn and tilt with the land. No other zone changes (src\gfx\d3d8_ride_sky.h, src\gfx\d3d8_water_ride.h, src\gfx\d3d8_casters.h, src\gfx\d3d8_sun.c, src\gfx\d3d8_water*.h, src\gfx\sky.c, src\gfx\gfx_d3d12.c, src\gfx\gfx_d3d11.c, src\core\graphics_rides.h, src\core\graphics.cpp, addons\vanacore\vana\data.lua, vanacore.example.ini, docs\reference.md, src\gfx\test)
- Zone lines in Davoi should now be marked, the way out to Jugner Forest and the five into the Monastic Cavern. A zone's model DAT can have several sections of trigger boxes, and only the first was read: Davoi has five, with its zone lines in the second, so none was found. Every section is now read, in every zone (src\core\zonefloor.cpp, src\core\zonefloor.hpp, docs\reference.md)

### Fixed
- Retail started through Steam should no longer close as it starts on a Steam Deck or Linux. Proton answers for Steam's steamclient.dll with its own bridge to the Linux Steam, where the two functions VanaCore calls to connect (Steam_CreateSteamPipe, Steam_ConnectToGlobalUser) are only stubs, and calling one ends the game. VanaCore now leaves its Steam step out where that bridge is loaded, whatever retail.steam says, with a line in the log: Steam runs outside Proton there and follows the game itself. Windows, and a Windows Steam in other Wines, are as before. Reported in issue 112 (src\core\steam.cpp, src\core\steam.hpp, docs\reference.md)
- Crowded places with HD textures should no longer close the game with error FFXI-2002. VanaCore gives the game more memory for models and textures when its 192 MB is full, but the game's allocator says the error itself as it fails, before VanaCore could add any. The error is now held back on the first try, and said only when there's nothing more to give (src\core\resmem.cpp, docs\ffximain-offsets.md)

## 0.9.107

### Fixed
- Mouse Look and /freecam should no longer lose part of a turn on Linux with older Proton versions, by an amount that changed with the scene. Under Wine the cursor's place is as old as the last look at the X server's events, and putting the cursor back drops the movement not looked at yet. Proton 9's PeekMessage hands over a waiting mouse message without looking first, so the movement made while the frame limit waited was lost: about half the turn, more or less of it as the scene took longer to draw. Wine is now made to take in the waiting movement before the cursor is read (src\core\camera_flymouse.h)

## 0.9.106

### Fixed
- Mouse Look should no longer stutter as you turn the camera, or hold and jump back when it passes close to walls. Three times a second the game posts itself a message to run a frame at once, and that frame started before the mouse's messages were read: the camera stood still for it and turned twice as far in the next. The cursor is now read once every frame while Mouse Look turns the camera. Near a wall beside the camera, the game slides it aside, which Mouse Look took back the next frame: past a corner the camera held still, went back a little and then jumped on. The slide is left out while Mouse Look turns the camera (src\core\camera_mouselook.h, src\core\camera_flymouse.h, src\core\camera_walls.h, src\core\camera.cpp, docs\reference.md, docs\ffximain-offsets.md)

## 0.9.105

### Changed
- Apollyon should now run much faster with the draw distance extended. The zone has no view lists and 15,556 pieces, twice Al'Taieu's, so every piece in view out to the draw distance was drawn: at the default 1250 yalms about 3,000 on average and up to 8,000, against about 150 at the game's own distance. Small pieces far off (pillars, low walls, rubble: narrower than 6% of how far off they are, past the game's own distance) are now left out there, about a fifth of what was in view staying, with the far floors, trees and big structures kept. Draw the whole zone in view (drawdistance.full=1) still draws all of it (src\core\distance.cpp, vanacore.example.ini, docs\reference.md)

### Fixed
- Logging out after a long session should no longer get stuck on a black title screen. The lobby's data link to the server is opened once at login and says nothing while you play, and the server only checks it every 5 minutes, so a router or firewall that forgets quiet connections by then cuts it. The server drops the session with it and refuses the title screen after the logout. The link now has a TCP keepalive after each quiet minute, plain or over TLS (src\core\loader_lobby.h, src\core\loader.cpp, docs\reference.md)

## 0.9.104

### New
- **Addons:** Addons can now put fire, ice, water, lightning and other elements on your weapons and armour.
- **Addons:** Addons can now leave glowing or painted footprints where your feet land, even on slopes and stairs.
- **Addons:** Addons now have 13 weapon trail styles, six light saber hilts and twelve energy weapon shapes to choose from.
- **Search:** Your /sea results can now use True Font, with a font, size and style of their own (Vana > Game Options > Windows).
- **HUD Manager:** You can now move and resize the box you type passwords into, such as at Castle Oztroja's Brass Statues.

### Fixed
- **Addons:** Sparks from your hits should now fly from the spot where your weapon touches the target.
- **Addons:** Addon windows should no longer jump back to an old place or size when you play with two or more games open.
- **Addons:** Game windows hidden by an addon should no longer leave bits of themselves on screen, such as over the VanaMaps minimap.
- **Stone Relief:** Raised kerbs, such as those around Upper Jeuno, should no longer look like paper hanging over the street.
- **True Sky:** The sun's glow and clouds should no longer show through solid things, such as the sides of a moving train.
- **Water:** Foam should now go all the way around dock posts and lamp poles instead of showing as square patches.

## 0.9.103

### New
- The addon docs' API summary and the in-game API Explorer now list the players in vana.gameui.window's result, with each one's job, sub job and levels, so the new field can be found without reading the guide. The two game functions it hooks, their signatures and the player's fields are written down in the offsets list, and the new header shows in the project (docs\addons\15-api-reference.md, addons\vanacore\apiexplorer\reference.lua, docs\ffximain-offsets.md, docs\html\index.html, src\core\VanaCore.Core.vcxproj)
- Addons can now put a glow on a character's armour as well as their weapons, trails of light after a weapon as it swings, light sabers in place of weapons, and sparks where a blow lands. vana.world.glow takes the head, body, hands, legs, feet and face, a look for each piece, each part's own texture's colours, how far the glow reaches and how finely it's drawn. vana.world.trail, vana.world.saber and vana.world.sparks are new. A held weapon's place is read from the bone its mesh hangs on as the game draws it, so trails and sabers follow the hand, and sparks wait for the blade to come nearest the target, since the server says a blow has hit before its swing is seen. Only the player's own game shows any of it, and nothing is hooked until an addon asks. Direct3D 12 and 11 (src\core\weaponglow.cpp, src\core\weaponglow.hpp, src\core\weaponfx.cpp, src\core\weaponfx.hpp, src\core\weaponparts.hpp, src\core\weaponsparks.cpp, src\core\weaponsparks.hpp, src\core\widgets.cpp, src\gfx\d3d8_weapon_fx.h, src\gfx\d3d8_weapon_glow.h, src\gfx\gfx_glow_added.h, src\gfx\gfx_d3d11_glow.h, src\gfx\gfx_d3d12_glow.h, src\gfx\native\native.c, src\gfx\vanacore_gfx.h, docs\addons\18-widgets.md, docs\addons\15-api-reference.md, docs\ffximain-offsets.md, docs\html\index.html, addons\vanacore\apiexplorer\reference.lua)

### Fixed
- Sparks an addon asks for with vana.world.sparks now fly from the spot where the weapon touches its target, and each blow of a double or triple attack can have its own. The line of the blade is traced as it swings against every triangle of the target's model, as it stands that frame, and on 2.5 yalms past the tip, since many of the game's swings stop short of the monster. When it touches nothing, the sparks fly at the moment the attack's motion says its blow lands, when the game shows the damage and the target flinches. The new option blow says which result of the server's action a burst is for; without it there is only the wait to go by, as before. The function the game puts a blow's result out with is hooked the first time an addon asks for sparks, and left alone in a build where it isn't as known (src\core\weaponbody.cpp, src\core\weaponbody.hpp, src\core\weaponsparks.cpp, src\core\weaponsparks.hpp, src\core\weaponfx.cpp, src\core\weaponfx.hpp, src\core\weaponglow.cpp, src\core\VanaCore.Core.vcxproj, docs\addons\18-widgets.md, docs\addons\15-api-reference.md, docs\ffximain-offsets.md, docs\html\index.html, addons\vanacore\apiexplorer\reference.lua)
- Settled snow and the wearer's own shadow should no longer land on a light saber's handle. The handle was marked as part of the scenery, so snow lay white on it and the shadow of whoever held it made it black; it's now marked as a piece of the character, as the rest of them is. Direct3D 12 and 11 (src\gfx\d3d8_weapon_fx.h)
- Addons can now read the job, sub job and levels of each player in a list that shows them, /sea's results and the linkshell list, with vana.gameui.window(name).players. The game draws the jobs as pictures, so they weren't in the window's lines. Each player on screen comes with their name, main_job, main_job_level, sub_job, sub_job_level and where the jobs are drawn, and vana.gameui.watch calls back when they change. Only what the game shows is given: a player on /anon has 0 for all of them. The two functions the game draws the jobs with are hooked the first time a window is read or watched, and left alone in a build where they aren't as known (src\core\gamewin_players.h, src\core\gamewin.cpp, src\core\gamewin.hpp, src\core\lua_gamewin.cpp, docs\addons\07-game-interface.md, docs\reference.md)
- The river in Giddeus should no longer have squares of water missing, or a brown strip with foam round it along the foot of the wall, and the edge of a cliff's or a roof's reflection in the water now fades into the sky's in every zone instead of ending at a hard line (issue 106). The missing squares were cells the flood left out where a rock leans over the river: it took the rock for the floor there, and now looks for the water's own floor under it. The strip was the shore's foam and fade taking the lip of a rock that hangs a hand or two over the water for a bank: the water thinned to nothing straight under it. A rock with the river's bed to be seen under its lip is no shore now, wherever one hangs low over water. For the reflections, the mirrored zone's cover is looked at round each pixel and the sky's share gives way to it over a short way, while thin things and characters stay clear. Direct3D 12 and 11 (src\gfx\d3d8_water_fill.h, src\gfx\grass.c, src\gfx\grass.h, src\gfx\gfx_hlsl_water.h, src\gfx\gfx_hlsl_water_mirror.h, docs\reference.md)

## 0.9.102

### Fixed
- The game should no longer crash as it starts when Windows briefly refuses to open one of its data files. The game doesn't check its first one, ROM\0\0.DAT: refused with "access denied" for a moment, it was used as if it had loaded, and the game crashed at FFXiMain.dll+0x6B41D. A DAT under the FFXI folder that Windows refuses to open for reading (access denied, or in use) is now tried again every 50 ms for up to 2 seconds, and for 6 seconds over a whole game, after which a refusal is taken as it comes. Files that are missing, opened to write, or not the game's are left as they were. Each refusal is written to the log with how long it took (src\core\pivot.cpp)

## 0.9.101

### Changed
- VanaCore App 0.1.31

### Fixed
- A Windower alias of a single command now runs it instead of saying it in chat: with alias attack input /attack in a script, the game's own Attack should no longer say "input /attack 17846286" while nobody attacks. An alias's command was read in Windower's console form only when it held several commands split by a semicolon; a single one ran as it was written. One added with Windower's alias (a script's, an addon's send_command, //alias) is now always read so, and so is any that starts with input; any other text given to /alias without a slash is still said, as on Ashita. Windower's @ before a command (@input /ma) is taken off in aliases, binds and its plugins' commands (src\core\aliases.cpp, src\core\aliases.hpp, src\core\binds.cpp, src\core\compat\windower\objects.cpp, docs\reference.md)
- With DLSS 5 on, a player behind a summon's see-through wing should no longer show as a bright shape on it. With the glow effects drawn after DLSS 5, the lamps' and spells' light was laid on DLSS's output without the surfaces' own colour, so the light worked out for the player behind was multiplied by the wing's bright picture. The surfaces' own colour is now read there too, from the nine scene pixels round each output pixel so it holds still under the jitter, and the depth at the output's size goes by its own slot. Lamp light with DLSS 5 on now matches DLSS 5 off, on snow and grass as well (src\gfx\gfx_d3d12.c, src\gfx\gfx_d3d12_slight_hlsl.h, src\gfx\gfx_d3d12_snow_hlsl.h, src\gfx\gfx_d3d11.c)
- Movalpolos' rocks should no longer end in hard, cut-off edges with Bump Mapping and Ambient Light Strength both on: they fade into the dark again, as they do with Bump Mapping off. The zone has no cave walls; its rocks are painted black in their vertices where they end, over black fog. The game's bump shader multiplies the ambient light by that colour, but Ambient Light's least level was added after the multiply, so it lit what is painted black. It is now multiplied by the vertex colour too, as it already was for draws without the bump shader. In every zone with both settings on, surfaces painted dark take less of the ambient light than before (src\gfx\gfx_hlsl_shaders.c, docs\reference.md)
- VanaCore App: your support files now say what Windows recorded in the last week, so a power loss, a blue screen, a graphics driver reset or a hardware error can be told from a crash of the game. Our own logs just stop when the PC goes down, and nothing in them says why. Package Support Files (the App's Logs tab and the game's /logs window) adds windows-events.txt: power losses, blue screens, starts, shutdowns, sleep, battery and mains, heat, driver resets, hardware, memory and disk errors, and the crashes and hangs of the game's and VanaCore's own programs. Other programs' crashes, the Windows user name, the PC's name and folder names are left out. It needs no administrator rights and adds 5 seconds at most. Windows events in the App's Settings, under Logging, turns it off ([logging] support.events, on by default) (src\core\support_events.cpp, src\core\support_events.hpp, src\core\support.cpp, src\core\support.hpp, src\core\console_logging.cpp, src\core\VanaCore.Core.vcxproj, app\dll\home_settings.cpp, app\dll\home_profiles.cpp, app\dll\VanaCoreApp.Dll.vcxproj, docs\reference.md, docs\support-files.md, vanacore.example.ini)
- Fix Auto Run/Walk is on by default: below 60 FPS your character's run animation no longer plays faster on auto-run than with the key held. With the key held the game plays the run at a fixed rate; on auto-run (and /follow) it works the rate out from the distance moved this frame, by the frame's uncut time, over the tick, which is cut to whole 60ths, so at 50 FPS a run counted as 1.2 runs. Frame pacing then played the motion by the frame's real time as well, which counted it twice. The setting, [client] autorun.walk, already gives that sum the uncut time, but it was off by default and described only for a walk that showed as a slow run. Only the animation differed: the distance moved is the same either way. A file that has it set to 0 keeps it off (src\core\framepacing.cpp, addons\vanacore\vana\data.lua, docs\reference.md, docs\ffximain-offsets.md, vanacore.example.ini)

## 0.9.100

### Changed
- **True Font:** Your Japanese font now also applies to weapon skill names, other menu lists, chat and target names (Vana > Game Options > True Font).
- **True Font:** You can now use .ttc fonts, such as Meiryo, from VanaCore's fonts folder.

### Fixed
- **Windower Addon: Sage:** Sage should no longer disconnect on some characters when several of them zone together.
- **Windower Addons:** Addons should no longer lose track of your character while you change zones.

## 0.9.99

### Fixed
- Equipment Stats on retail counts bonuses it missed or got wrong (issue 74, reported by Tyverion, whose patch this is built on). Null Masque's Haste and Regen and Gishdubar Sash's "received" bonuses are counted, the bonuses for citizens of one nation count for that nation's players (all 15 items, 4 before), a "Right ear:" bonus or augment counts only in that ear, path gear's augments are read, and Gishdubar Sash and Arke Corazza no longer have another item's stats. The item data comes from the CatsEyeXI server, so on retail an item's own description now fills in what it lacks: a Haste or spell interruption rate written without a sign ran into the next label, labels wrapped over two lines weren't known, and conditions weren't read. The two items whose rows are another item's are told by their id and their description's fingerprint. Path gear is kind 2 with flag 0x20, three pairs of an id and a byte, by the ids Windower's extdata.lua has for the wearer's stats. An ordinary augment the game's item help can't read falls back to the table with its scale put right, and a charged item is one whose own record has charges, not one on the server's list. A weapon's own damage, delay and skill (Dagger skill +242) aren't bonuses and aren't counted, Magic Accuracy skill is the highest worn, and a pet's bonuses after "Domain Invasion:" or "Dynamis (D):" are left out, as those can't be told. CatsEyeXI is unchanged: all 18,401 weapons and armour pieces come out as before. Checked offline against both installs' items (src\core\equipstats_items.h, src\core\equipstats.cpp, src\core\equipstats_augments.h, src\core\equipstats_check.h, src\core\equipstats_dump.h, src\core\equipstats_lua.h, src\core\equipdesc.cpp, src\core\equipdesc.hpp, src\core\equipaug.cpp, src\core\equipaug.hpp, src\core\compat\ashita\resources.cpp, src\core\compat\ashita\host.hpp, src\core\VanaCore.Core.vcxproj, src\core\test\equipdesc_test.cpp, src\core\test\equipaug_test.cpp, docs\reference.md, docs\addons\04-game-data.md, docs\html\index.html, CONTRIBUTORS.md)

## 0.9.98

### Changed
- A box dragged in the HUD Manager stops where its window can really go, with the mouse and with the arrow keys, instead of jumping back when it's let go. The interface can stop short of the window's edges ([ui] aspect), and the box went on into the strip at the side where no game window goes. Each window says how far it reaches: the interface's area, less or more for one with a Scale, and past it for the compass and the clock, which are placed by their middle or edge (src\core\outline.cpp, src\core\outline.hpp, src\core\hudwin_outline.h, src\core\castbar.cpp, src\core\targetwin.cpp, src\core\chat.cpp)

### Fixed
- vana.gameui.window names the Action Menu's rows as the player sees them. An addon that looked for Trade on another player was given row 5, which opens Items; Trade was row 6, named Invite. The menu's layout has a fixed label on each row that the game never shows: its handler lists the commands that apply now (the target, the party, the zone) and draws the first one's label on row 1, the next on row 2, and the cursor and press go by those places. The rows' text now comes from that list, for the Action Menu and Monstrosity's, with buttons added to it included; a row past the last command has none. Buttons a menu draws itself (the main menu's Map, the Party menu's Find Member, the search menus' choices) have the label its last draw gave them. Row numbers mean what they did (src\core\rowlabels.cpp, src\core\rowlabels.hpp, src\core\gamewin.cpp, src\core\gamewin.hpp, src\core\menubuttons.cpp, src\core\menubuttons.hpp, src\core\VanaCore.Core.vcxproj, docs\addons\07-game-interface.md, docs\html\index.html)
- UI aspect ratio has a new choice, Window's shape: the menus are laid out at the window's own shape, so they reach all four edges and aren't stretched. Game resolution stays the default. In a window of another shape than the game's resolution (a title bar and the taskbar taking some of its height is enough), the menus kept the resolution's shape in the middle, and no game window could be moved into the strips at the sides; Fill the window reached the edges but stretched them. With [ui] aspect=window the menus' size, whatever UI resolution is, is given the window's shape and follows it, and the renderer draws it at the screen's resolution (src\core\uiscale.cpp, src\core\uiscale.hpp, src\core\graphics.cpp, src\core\graphics.hpp, src\core\graphics_ui_shape.h, src\gfx\d3d8.c, src\gfx\native\native.c, src\gfx\native\user32.h, src\gfx\vanacore_gfx.h, addons\vanacore\vana\data.lua, docs\reference.md)

## 0.9.97

### Changed
- **Pivot:** Your overlays' names now show in red while Pivot is off, so you can tell they aren't being used (Vana > Pivot).
- **VanaCore App:** The Pivot tab now shows your overlays' names in red while Pivot is off, too.

### Fixed
- **Shadows:** Shadows from trees and NPCs, like the holiday trees in the cities, should no longer vanish when you turn away from them.
- **Sun:** The sun's glare should no longer turn walls and water white as you turn the camera.
- **DirectX 12:** Your game should now recover after a graphics driver reset when Lamp Lights or Shiny Gear is on.

## 0.9.96

### New
- **Pivot:** Your pivot folder is now created for you next to VanaCore, ready for your maps and HD packs.
- **Pivot:** You can now check your Pivot setup in game or in VanaCore App, and it tells you what needs fixing (Vana > Pivot).
- **Pivot:** You can now open your pivot folder straight from the game (Vana > Pivot).
- **Addons:** Addons can now open a folder on your PC for you.

### Changed
- **VanaCore App:** The Pivot tab now finds packs kept inside another folder, such as map packs that come in several sizes.

### Fixed
- **Pivot:** You should no longer be told a CatsEyeXI folder is missing when you play on retail or another server.
- **Windower Addon: Sage:** It should no longer stop on some of your characters when several of them zone together.
- **Windower Addon: Sage:** Your game should no longer crash when you use Sage with the DirectX 9, 11 or 12 renderers.

## 0.9.95

### Fixed
- Windower Addon: Sage: the game should no longer crash with it on the Direct3D 8 renderer.

## 0.9.94

### Fixed
- Addons can now move the sub-target cursor and change its arrow. vana.game.set_sub_target(index) puts the cursor <st>, <stpc> or <stnpc> has up on that entity and leaves the main target as it is, so a nameplate can be clicked to pick its own monster among several of one name; vana.game.set_target always changed the main one, as the game's call was only ever made for that. vana.game.target() has sub_cursor, what the cursor is on with or without a main target. sub_target_arrow is an element of its own for vana.gameui.hide and vana.gameui.image, apart from target_arrow. The Target window's size should no longer move or resize the sub target's arrow: the check for the game's draw of it never matched, so it was drawn at the window's scale. The addon docs say how to cast on an entity by its server id (vana.chat.run's mode 0), and /api has a snippet for each (src\core\compat\ashita\memory.cpp, src\core\compat\ashita\host.hpp, src\core\game.cpp, src\core\game.hpp, src\core\gameui.cpp, src\core\targetwin.cpp, src\core\targetwin.hpp, src\core\lua_api.cpp, src\core\lua_api_target.h, src\core\lua\vana.lua, addons\vanacore\apiexplorer, docs\addons, docs\plugins\README.md, docs\reference.md, docs\ffximain-offsets.md, docs\html\index.html)
- Windower Addon: TrustSupport: its invisible pictures should no longer block clicks on the game or on other addons' windows. Once a Windower addon handles the mouse, every picture it draws took the mouse over it, wholly see-through ones too, and TrustSupport keeps its window's pictures on screen at no opacity from its load until that window is first closed. A picture that can't be seen no longer takes a click, for any Windower addon (src\core\lua\compat\windower.lua)
- The main menu's second page, and the other menus it opens, should no longer appear in the game's own place when the main menu has been moved. They were moved only when they opened exactly where the main menu was last seen before its move, and that was the old place once the interface's size had changed. The place is now worked out from the screen as it is. With the main menu near the top left, Menu Content no longer moves such a menu a second time (src\core\hudwin.cpp, src\core\hudwin_follow.h, src\core\VanaCore.Core.vcxproj)

## 0.9.93

### Fixed
- Buttons and tabs in the /vana window, the HUD Manager and /hud's Addon View should no longer ignore clicks while a Windower addon has something on screen in the same place. Once a Windower addon handles the mouse, every picture and text it draws takes the mouse, see-through ones too, and those boxes were asked before VanaCore's own windows, so a press over one never reached the window it was meant for. VanaCore's own windows now come first wherever they are in front, and a Windower addon doesn't hear a click one of them took, so one click doesn't act twice. Other addons' windows are as before (src\core\window.cpp, src\core\gui.cpp, src\core\gui.hpp, src\core\addons.cpp, src\core\addons.hpp, src\core\ui.hpp)

## 0.9.92

### Fixed
- Releases take less time. A new VanaCore App is built beside VanaCore in the same run (release.yaml's app box) and both are published together, and if either build fails neither goes out. The installer is made once, from the signed package, before anything is released, by a script release.yaml and installer.yaml share. AsmJit and LuaJIT are compiled on every core instead of a file at a time. The lint runs its checks at the same time and, away from GitHub, keeps cppcheck's results and the shaders that compiled, so only what changed is checked again (.github\workflows\app.yaml, .github\workflows\installer.yaml, .github\workflows\release.yaml, .github\scripts\build_installer.ps1, src\core\VanaCore.Core.vcxproj, third_party\build-luajit.cmd, tools\lint\lint.py, tools\lint\d3d11_fx.py, CLAUDE.md, README.md, app\README.md, docs\reference.md)
- The water in Port San d'Oria should no longer turn black and see-through while an item such as a creel of moat carp is used. The sea's level was taken from the tiles on the harbour's bed, 4.5 yalms under the surface, so our sea lay on the bed's black sheet and faded out there, and only the game's own surface sheets hid it. Those are drawn after any effect near the player. A see-through water sheet that covers the tile the level came from, 2 to 8 yalms over it, is now taken as the surface and the tiles as what lies under it, so the sea is drawn at the surface every frame (src\gfx\d3d8_water_level.h, src\gfx\d3d8_water.h)

## 0.9.91

### New
- Our console window is now /logs, and /console <command> (and /con) always runs the command as Windower does, for macros written for it. The two shared one name, told apart by a switch in Client > Commands, which is gone: /logs takes on, off, clear and an addon's or a plugin's name as /console did, and /console alone says where the window went. The window has two new buttons. Logging opens the switches of /vana > Client > Developer > Logging, the same settings. Package Support Files makes support\support-files.zip, as the VanaCore App's button does, on a thread of its own, and shows it in Explorer. The App and the game now make it with the same code, which writes the zip a piece at a time, as a 32-bit game has little memory to spare (src\core\console.cpp, src\core\console.hpp, src\core\console_logging.cpp, src\core\console_logging.hpp, src\core\support.cpp, src\core\support.hpp, src\core\zipread.cpp, src\core\zipread.hpp, src\core\chat_raw.h, src\core\cmdhelp.cpp, src\core\commands.cpp, src\core\commands.hpp, src\core\addons.cpp, src\core\VanaCore.Core.vcxproj, app\dll, addons\vanacore\vana, docs\reference.md, docs\support-files.md, vanacore.example.ini)

### Changed
- VanaCore App 0.1.28

### Fixed
- Far islands in Ru'Aun Gardens and Escha - Ru'Aun are no longer drawn twice over with the scenery's draw distance raised, which put stripes on their stairs and speckles on their ground. The zones hold a simple copy of each island for far off and the detailed one in pieces, and past the game's own distance both were drawn wherever the two are cut up differently. The pieces are matched to their copy by name and place now and only one of the two is drawn, with the detailed one's steps, which are small pieces of their own, drawn wherever it is (src\core\distance_twins.h, src\core\distance.cpp, src\core\VanaCore.Core.vcxproj)
- Shadows should no longer have dark square patches in them on the panels of Ru'Aun Gardens' pillars. The game shows a detailed model of the island you're on and hides the simple one that stands in for it, but the sun's shadows were still cast from the simple one, whose flat front is up to 0.7 yalms before the sunken panels. The detailed model casts in its place now, and the simple one casts nothing while it's hidden; houses' and shops' rooms are kept the same way and get the same (src\core\zonemesh.cpp, src\core\zonemesh.hpp, src\core\zone_casters.cpp, src\core\zone_casters.hpp, src\core\casters.cpp, src\gfx\zonemesh.c, src\gfx\zonemesh.h, src\gfx\vanacore_gfx.h, src\gfx\native\native.c, docs\reference.md)
- Settled snow should no longer lie on the plants alone in Ru'Aun Gardens, with the ground around them bare. The islands are kept in files of their own, as a building's rooms are, and were taken for rooms, so their own ground was a ceiling and everything on it was indoors. Only what has a ceiling right by it is taken for a room there now, and the rest goes by the outdoor rule; the snow and the rain go by the same map (src\core\shelter.cpp)
- Ru'Aun Gardens' islands should no longer be covered in flat purple floors and walls with the scenery's draw distance raised. Many zones hold untextured shapes the player walks on and runs into and never sees, marked with a distance of their own of 1 yalm, and Objects' ring drew them as far as everything else that has a distance of its own. They keep their own now, in the game's five tests and in the Debug window's map (src\core\distance_rings.h, src\core\distance_view.h, docs\reference.md)
- A macro that changes the macro page with /macro set or /macro book should no longer run the new page's macro as well while its number key is still held. The game runs a macro on the key's press alone, but a read of the keyboard that VanaCore kept from it, as while a window has the keyboard, made a held key look let go and then pressed again. A number key held through such a read, or as a /macro line runs, now stays up for the game until it's let go; no other key is touched (src\core\input_numbers.h, src\core\input.cpp, src\core\input.hpp, src\core\chat.cpp, src\core\chat_raw.h, src\core\VanaCore.Core.vcxproj)
- Macros written for Windower, /console send @others follow Name for one, should no longer open the console over the game when the switch that runs them is off. The word after /console was taken for an addon's name and its lines were shown, whatever came after it; only a name alone does that now, and a longer line says in chat where the switch is. The switch is now called Run /console commands directly (aka Windower) and sits in under /console in /vana > Client > Commands; its key is the same, so whoever has it on keeps it (console.windower) (src\core\console.cpp, addons\vanacore\vana\data.lua, docs\reference.md)
- The 3D scene should no longer stand still on one picture, with the names and the interface still moving over it, after the graphics driver resets with FSR or DLSS on. Both run in a helper program of their own, and when the driver reset only that program's device, or every frame failed, it went on answering as if all was well and the game went on showing its last good picture. The helper now looks for both, gives up after a reset or 30 failed frames running, and says so: FSR drops to FSR 1, DLSS goes off with the scene back at its full size, and frame generation goes off alone where only it fails. Turning FSR or DLSS off and on again starts a fresh helper (src\dlss\dlss_stopped.h, src\dlss\dlss_helper.cpp, src\dlss\VanaCore.Dlss.vcxproj, src\gfx\gfx_d3d12_helper_lost.h, src\gfx\gfx_d3d12.c, src\gfx\VanaCore.Gfx.vcxproj, docs\reference.md)
- Shadows should no longer have bright, hard-edged pieces in them at the foot of cliffs and walls at dawn and dusk, as they did in Giddeus. There were two causes. Level ground at a cliff's foot has a smooth normal that leans with the cliff's, so it was taken for curved rock and the casters close to it were left out, which lit whole polygons of it; a floor is told by its own plane too now. And the shadow maps are asked from a little toward the light, so a strip of ground 5 to 17 cm wide right behind a wall came out lit, wider the lower the light; lit ground now looks for the wall's shadow a little farther out, and is shaded where the wall stands between. It holds in every zone, and with Direct3D 11 as well (src\gfx\gfx_d3d12_foot_hlsl.h, src\gfx\gfx_d3d12.c, src\gfx\VanaCore.Gfx.vcxproj)
- Settled snow should no longer leave a bare strip across the road in Port Jeuno. A vaulted cellar runs under that road, and a room's shelter began 1.6 yalms over its ceiling, which reached up through the road whenever the game had the cellar loaded, so the snow and the rain took the road there for indoors. It begins three tenths of a yalm over the ceiling now, which is all it takes to keep the snow off everything in the room, and goes by the highest ceiling near each spot, so a sloping one doesn't stand out of it. The rule is the same for the houses and cellars of every zone (src\core\shelter.cpp)

## 0.9.90

### New
- **Water Shader:** Characters, NPCs and monsters can now leave ripples as they move through water, off by default (Vana > Mods > Water Shader > Character & NPC ripples).
- **Water Shader:** Fine silt and bits of leaf now drift in the water, and you can change how much (Vana > Mods > Water Shader > Debris).
- **Water Shader:** You can now choose how glossy the water is, from soft to a full mirror (Vana > Mods > Water Shader > Shine).
- **Addons:** Addons can now make a character's weapons glow in a colour, shown only on your own screen.

### Changed
- **Water Shader:** Water is now softer and less like a mirror, with more of the bed showing when you look down.
- **Water Shader:** Reflection strength now has separate settings for night and day, and the reflection options have plainer names (Vana > Mods > Water Shader > Reflections).
- **Settling Snow:** Thin patches are now fainter by default, so open ground should look less bare.

### Fixed
- **Water Shader:** Foam along the shore should now be thin and soft, instead of wide, bright and cracked.
- **Water Shader:** Overlapping water, such as the pools in Giddeus, should no longer flicker or show hard edges.
- **Water Shader:** Characters standing in water should no longer have foam shapes or a blue rim around them.
- **Settling Snow:** Snow should no longer smear up steep rock, stop in hard lines at walls, or shine at their foot at dusk.
- **Settling Snow:** Small palms and shrubs should no longer leave large bare patches in the snow around them.
- **Flickering:** Snowy river banks and other scenery should no longer flash for a single frame.
- **Ashita Addons:** Key binds should no longer fail when you have an alias named /bind.
- **Game Window:** The game should no longer open as a narrow strip at the side of your screen.

## 0.9.89

### Fixed
- **Windower Addon: GearSwap:** Your Geo- spells should no longer land on you instead of where you aimed them.

## 0.9.88

### Changed
- **Performance:** Large zones such as North Gustaberg should now need much less memory to load their shadows.

### Fixed
- **Targeting:** Characters and doors completely hidden behind walls or floors should no longer be targetable.
- **Check Window:** Empty slots should now use the same slot name settings as your Equipment window (Vana > Game Options > Equipment).
- **Shadows:** Invisible walls should no longer cast shadows when the game is short of memory.
- **Screenshots:** The game's own screenshot key should no longer freeze the game when Windows blocks its screenshots folder.

## 0.9.87

### New
- **Settling Snow:** Snow now thins out in patches on open ground by default, and you can change how much (Vana > Mods > Snow Effects > Thin patches).

### Changed
- **Draw Distance:** World and Scenery and Objects are now set in yalms, the same in every zone, and your saved settings are converted (Vana > Graphics > Draw distance).
- **Draw Distance:** Trees, rocks and other objects now show out to 1,250 yalms by default, so lower Objects if your frame rate drops.
- **Draw Distance:** Characters shown at once is now called Character Count, and holding a frame rate in crowds has moved to Advanced Settings.
- **Reflections:** Reflections and wet shine on the ground now fade away as snow settles over them.
- **Sun Disc:** The Size slider now goes from 0.05 to 1 in finer steps, and larger saved sizes become 1 (Vana > Graphics > Lighting).

### Fixed
- **Settling Snow:** Snow should no longer lie indoors, in tunnels, or in rivers and other water, near or far.
- **Settling Snow:** Snow in Port Jeuno should no longer flash up in full for a moment as you pass houses and shops.
- **Settling Snow:** Snow should now fade out softly on rocks, slopes and kerbs, instead of ending in hard straight lines.
- **Settling Snow:** Snow should no longer cover Christmas decorations, or take on the colour of the grass around street lamps.
- **Settling Snow:** Snow should now build up slowly on players, instead of appearing all at once.
- **Draw Distance:** Large scenery, such as the crag in Tahrongi Canyon, should no longer go missing at long distances.
- **Sun Disc:** The sun should now go behind True Sky's clouds instead of shining in front of them.
- **Mass Grass:** Grass around street lamps should no longer glow orange during the day.
- **Screenshots:** The game's own screenshot key should no longer freeze the game on retail.
- **Windower Addon: FFXIChecklist:** The addon should now open and pick up your character's details when you log in.

## 0.9.86

### New
- You can now mark addons as favourites, with the star on an addon's row or a right-click on it. The list has All, Favourites and Active tabs, and sits in a panel of its own under them. Favourites are kept in config\vanacore\addon_favourites.txt, shared by every character (addons\vanacore\vana\addons.lua, addons\vanacore\vana\addonpresets.lua, addons\vanacore\vana\vana.lua, docs\reference.md)

### Changed
- Everything in the /vana window now lines up on the same left and right edges, and the highlight under the mouse has rounder corners. The tab bars, the status boxes, the buttons at the top of a page, the Presets page and some of the small icons each had margins of their own (addons\vanacore\vana\draw.lua, addons\vanacore\vana\characters.lua, addons\vanacore\vana\addonpresets.lua, addons\vanacore\vana\vana.lua)
- An addon's GitHub link in its details opens in your browser when you click it. Only a page on github.com can be opened, its host compared whole, and any other link stays plain text (addons\vanacore\vana\addons.lua, docs\reference.md)
- XIHQ's Armoury Chest and Gear Set List should now stay beside a Character window you've resized, its menus and drop-down lists should open where you click, and its gamepad hand, button names and tooltips should line up with the window. The addon works their places out from the window at its own size, while VanaCore draws it scaled. One docked to a window, or opened from it by a click, a gamepad or a key, is now drawn against that window as it's drawn and at its scale, and dragging either moves both. What an addon draws over a scaled window for a gamepad is put where that window is drawn (src\core\layout.cpp, src\core\layout.hpp, src\core\layout_account.h, src\core\layout_drag.h, src\core\layout_attach.h, src\core\layout_clip.h, src\core\layout_pad.h, src\core\addons.cpp, src\core\VanaCore.Core.vcxproj, docs\reference.md)
- Ponds, rivers, waterfalls and fountains should now show as far away as the Scenery distance, with VanaCore's water and its reflections on them. The game draws most of them as effects that fade out at a distance of their own, 70 to 90 yalms for the fountain in Bastok Markets. Those that are the zone's water, by the directory they're kept in or by being a level sheet, have that distance and their fade moved out with [graphics] drawdistance (src\core\distance.cpp, src\core\distance_water.h, src\core\water.cpp, src\core\water.hpp, src\core\VanaCore.Core.vcxproj, docs\reference.md, addons\vanacore\vana\data.lua)
- The mouse pointer should now hide while you hold a button to turn the camera with Mouse look, or drag in /freecam, and come back where you pressed. The game sets its own cursor every frame, which put it back on the screen during the drag. FFXiMain's SetCursor import, held for [camera] mouse.hidecursor, is now held for these too, once addons and ImGui have had the frame, and a pointer an addon draws at the mouse goes with it (src\core\camera.cpp, src\core\camera.hpp, src\core\camera_mouselook.h, src\core\gui.cpp, src\core\hideui.cpp, src\core\hideui.hpp, src\core\overlay.cpp, docs\ffximain-offsets.md)

### Fixed
- XIHQ's minimap shows its map again instead of a black square. It hands its maps over as uncompressed DDS pictures, which D3DX reads and Windows' own decoder doesn't, so each one failed to load. VanaCore's D3DX reads them itself now, 8- to 32-bit (src\core\compat\ashita\d3dx.cpp, src\core\compat\ashita\d3dx_dds.h, src\core\VanaCore.Core.vcxproj, docs\reference.md)
- Settled snow should no longer lie inside tunnels, halls and caves seen from a distance. The roofs were known to 48 yalms from the camera and everything past that was taken for open sky. A second, coarser map of them now reaches some 250 yalms, laid a few rows a frame, and the snow reads it where the first one ends. Small covers, an awning say, still count only within 48 (src\gfx\d3d8_cover_far.h, src\gfx\d3d8_snowfall.h, src\gfx\gfx.h, src\gfx\gfx_backend.h, src\gfx\gfx_dispatch.c, src\gfx\gfx_thread.c, src\gfx\gfx_d3d11.c, src\gfx\gfx_d3d12.c, src\gfx\gfx_d3d12_floors.h, src\gfx\gfx_d3d12_snow_hlsl.h, docs\reference.md)
- Lit archways and tunnels should no longer flash bright for a moment, as the gate in Bastok Markets did every 0.7 seconds seen from across the square. The game draws a new copy of an effect once at no opacity before its script ends it, and those still wrote their depth in front of the walls, which VanaCore's effects then shaded. An added-on effect with an alpha of 0 that writes depth isn't drawn now (src\gfx\d3d8.c, src\gfx\d3d8_lamps.h)
- Stars, the sun and the moon should no longer flash through True Sky's clouds. An effect the game drew ahead of its sky, one frame in 62 or so in Bastok Markets, was taken for the end of the scene, and the stars and moon after it skipped the clouds' dimming for that frame. They're dimmed after the scene's end too now, and laid on at once there (src\gfx\d3d8.c, src\gfx\gfx_d3d12_sky.h)

### Misc
- Lint: the addon windows' code starts every value it keeps, with nothing changed in what it does (src\core\layout.cpp, src\core\layout_clip.h, src\core\layout_pad.h)

## 0.9.85

### New
- /vana > Options > Camera has a new switch, Mouse look, off by default ([camera] mouse.look): the right mouse button held turns the camera and your character with the mouse one to one, the left looks around while your character keeps going its way, and both held run forward. Mouse look speed under it sets how far it turns. A press is held back from the game until it's a drag, so a click is still the game's, and so is the mouse while locked on, in first person, in an event and over the game's windows. The camera's angle is set in the game's own camera code, the walk is given that angle, and the character's facing is set after the game's step (src\core\camera_mouselook.h, src\core\camera_flymouse.h, src\core\camera.cpp, src\core\camera.hpp, src\core\window_mouse.h, addons\vanacore\vana\data.lua, docs\ffximain-offsets.md, vanacore.example.ini, src\core\VanaCore.Core.vcxproj, docs\reference.md)

### Changed
- The HUD Manager's Addon View (/hud addons) now lists every addon window as an item of its own, "xihq - Character" say, with that window's X, Y and Scale alone, its own reset and the arrow keys; a box clicked in the game picks that window. An addon was one item, with all its windows' settings in one long list. /hud <addon> <window> opens it at that one (addons\vanacore\vana\hud.lua, addons\vanacore\vana\vana.lua, docs\reference.md)

### Fixed
- For developers: CustomNR, a sample program for the Custom DLSS / FSR .exe setting that runs a shader of your own on the 3D scene, taking edits to it as they're saved, or your own graphics DLL. It's source only, built by hand, and isn't part of VanaCore's download (docs\dlss-handler.md, tools\custom-nr\CustomNR.vcxproj, tools\custom-nr\SampleNR.vcxproj, tools\custom-nr\common.props, tools\custom-nr\plugin.h, tools\custom-nr\host.cpp, tools\custom-nr\sample.cpp, tools\custom-nr\check.inl, tools\custom-nr\Example.hlsl, docs\reference.md)
- Opening a file, folder or link from the game, /lac edit say, should no longer freeze it for a moment, or crash it on a PC with Windhawk. ShellExecute ran on the game's thread and started the program from inside the game, where Windhawk's hook on new processes crashes if the thread's stack is above 2 GB. A thread of VanaCore's now asks Explorer to open it, as a double click does, and calls ShellExecute only where Explorer isn't there. Ashita's execute, vana.system.open_url, /addon link and the screenshot folder use it (src\core\shellopen.cpp, src\core\shellopen.hpp, src\core\addons.cpp, src\core\lua_api.cpp, src\core\lua_ashita.cpp, src\core\screenshot.cpp, docs\addons\12-system.md, addons\vanacore\apiexplorer\reference.lua, src\core\VanaCore.Core.vcxproj)
- Snow should no longer fall or settle on the airships between Jeuno and San d'Oria, Bastok, Windurst and Kazham, where it lay on the deck under the roof (issue 107, reported by xavierre). Their files have sunshine alone, so all of it was VanaCore's, from the snow of weathers that aren't snow. VanaCam's own snow still works there (src\core\graphics_weather.h, src\gfx\d3d8_weather.h, CONTRIBUTORS.md, docs\reference.md)
- With Keep Addon Positions for this Account on, an addon's menus should no longer open off the screen, XIHQ's Main Menu lists say, whose buttons then seemed to do nothing. A menu that opens at another button each time was kept where it first opened, then the click on it was taken for a move of the player's. A window a click opens isn't kept until it's moved, one that opens somewhere else than it last did isn't held to a place, and one already kept wholly off the screen is forgotten (src\core\layout_account.h, docs\reference.md)
- Addon windows with a title bar of their own, XIHQ's say, should no longer shoot off, fall behind or run ahead of the mouse when dragged, and an addon's own mouse pointer should no longer be off to the side over a window that's scaled. VanaCore put ImGui's mouse back as it was several times a frame, which undid ImGui::ResetMouseDragDelta, so the whole way since the press was added every frame; a window with a kept place became an offset in the middle of the drag; and the whole frame had the mouse in the pixels of the scaled window under it. Now only that window has it so, between its Begin and End, and a window its addon drags is known by its going as far as the mouse does (src\core\layout.cpp, src\core\layout.hpp, src\core\layout_drag.h, src\core\mousespace.cpp, src\core\mousespace.hpp, src\core\ownspace.cpp, src\core\ownspace.hpp, src\core\gui.cpp, src\core\vanaui.cpp, src\core\VanaCore.Core.vcxproj, docs\reference.md)

## 0.9.84

### New
- VanaCore App: an account added twice to a private server, one for each screen say, now has its own settings each time. The settings file was named by the username alone, so both shared one. The second gets a file of its own, a copy of the first's, kept in the server's [accounts.files]; two that already share one are given one each as the App opens. Renaming an account keeps its settings file (app\dll\home_servers.cpp, app\dll\home.h, app\README.md)

### Changed
- /vana's Custom .exe setting, on the DLSS and FSR panels, now has a red * beside its name and "* Requires Game Restart" under it. Its star was the amber one of any setting that needs a restart, with nothing on the panel saying what it meant (addons\vanacore\vana\data.lua, addons\vanacore\vana\vana.lua)
- VanaCore App 0.1.27
- VanaCore App: the list beside START now scrolls to every profile or account. It stopped at the first six, with nothing to say there were more; it opens at the one in use. Clicking a profile on the Profiles tab also switches START from Multi-Account to that profile, and leaves the Multi Start switches as they are (app\dll\home.cpp, app\dll\home.h, app\dll\home_servers.cpp, app\README.md)

### Fixed
- /vana > Addons has a new switch, Keep Addon Positions for this Account, off by default: where every addon and plugin is, its scale, and the size of a window that can be resized are kept in the account's own settings, so one character can have a setup for each screen. Addons save their places per character in files every account shares, so two setups of one character moved each other's. Switched on, what's on the screen is saved as it is; after that a move is saved 3 seconds after it stops, and as its addon unloads or the game ends. An addon that loads is put where the account has it, whatever its own file says, and places are fitted to a screen of another size. Text and shapes (Bars) are matched by their pieces, so one that's hidden doesn't shift the rest. A window its addon moves about by itself keeps only its distance from there. Switched off, config\layout.json's places are back as they were. /vana reset ui backs up the account's settings file while it's on, and Copy Game Options leaves the new keys alone (src\core\layout_account.h, src\core\layout_saved.cpp, src\core\layout_saved.hpp, src\core\layout.cpp, src\core\layout.hpp, src\core\objectscale.hpp, src\core\ui.cpp, src\core\compat\ashita\fonts.cpp, src\core\addons.cpp, src\core\plugins.cpp, src\core\settings.cpp, src\core\settings.hpp, src\core\shutdown.cpp, src\core\VanaCore.Core.vcxproj, addons\vanacore\vana\addons.lua, addons\vanacore\vana\data.lua, docs\reference.md, docs\addons\06-drawing.md, vanacore.example.ini)
- Settled snow should no longer lie where a body covers itself from above, the inside of a Morbol mount's open mouth say, on players and their mounts alike. The coat on a character went by its facing alone, so a tongue under the whole of a head was as white as the back. Each character with snow on it is now drawn from straight above into a small depth map, and the coat leaves out what has a body well over it, thinning out toward an opening's edge; one that has shed its snow costs nothing (src\gfx\gfx_d3d12_snowtops.h, src\gfx\gfx_d3d12_snow_hlsl.h, src\gfx\gfx_d3d12_floors.h, src\gfx\gfx_d3d12_lamp_maps.h, src\gfx\gfx_d3d12.c, src\gfx\gfx_d3d11.c, src\gfx\VanaCore.Gfx.vcxproj, docs\reference.md)
- DLSS, DLSS 5, FSR and frame generation can run in a program of the player's own in place of VanaCore.Dlss.exe: Custom DLSS / FSR .exe, in the Advanced Settings of /vana's DLSS and FSR panels ([graphics] dlss.exe, unset by default), read as the game starts. VanaCore doesn't check the graphics card or the DLLs for a custom one, which says itself what it runs; a file that isn't there leaves VanaCore's own running, and presets never carry the setting. docs\dlss-handler.md says how to build one. Addons get vana.ui.open_file, Windows' Open dialog for one file, which the font and picture pickers now share (src\core\graphics.cpp, src\core\graphics_dlss.h, src\core\lua_api.cpp, src\gfx\gfx_d3d12.c, src\gfx\gfx_d3d11.c, src\gfx\gfx_shared.c, src\gfx\gfx_shared.h, src\gfx\native\native.c, src\gfx\vanacore_gfx.h, addons\vanacore\vana\data.lua, addons\vanacore\vana\vana.lua, addons\vanacore\apiexplorer\reference.lua, docs\dlss-handler.md, docs\reference.md, docs\addons\15-api-reference.md, docs\html\index.html, vanacore.example.ini)
- DLSS 5's "Allow on any RTX card" is gone from /vana, and [graphics.effects] dlss5_any_card with it: it lifted VanaCore's own check only, and NVIDIA's file refuses the other cards whatever it says. A value left in a settings file is no longer read, and DLSS 5 is for the RTX 50 alone (addons\vanacore\vana\data.lua, src\gfx\gfx_d3d12.c, src\gfx\vanacore_gfx.h, src\core\graphics.cpp, src\dlss\dlss_helper.cpp, src\dlss\dlss_notes.h, docs\reference.md, vanacore.example.ini)
- A small, flickering second picture of the 3D world should no longer show in the upper left of the screen under DirectX 12, as it could near lamps. Once the scene is done its draws are drawn again into targets of VanaCore's own (the lamps' surface colours, the smooth normals, the zone's curved surfaces and shiny gear), and their viewport was held within the target the game last drew to. Where that was a smaller one, the whole scene went into its upper left at that size. They now go by the scene's own size (src\gfx\gfx_d3d12.c, src\gfx\gfx_d3d12_gear.h)

## 0.9.83

### Changed
- VanaCore App 0.1.26
- VanaCore App: with Retail picked, the Addons tab marks each addon that can't work there with an amber "NOT FOR RETAIL" by its name, and pointing at its row says "This addon won't work on retail. Retail development is still a work in progress." It can still be switched on, and a private server's Addons tab has none of it. Players on retail switched on addons that need a private server's own packets, search server or content, and nothing said why they did nothing. Which ones is "no_retail" in an addon's flags in cexi-addons' addons.json, which the App reads as it opens now even when it has no addon of its own to check (app\dll\bundled.cpp, app\dll\bundled.h, app\dll\home.h, app\dll\home_addons.cpp, app\dll\home_bundled.cpp, app\README.md)
- Ashita addons that make their key binds by running a /bind line from their own code now get them: statustimers' key navigation (select, move left and right, cancel, exit) did nothing. Such an addon runs "/bind <key> /statustimers nav <action>" at once through the chat manager's ExecuteScriptString, not queued, so the line comes to the command handler inside the addon's own call. VanaCore's own commands are left out there, since one unloading an addon would close the Lua that is running, and /bind went on to the game as an unknown command without a word. A bind touches no addon, and Ashita binds it there and then, so /bind, /unbind and /unbindall are now taken inside an addon's call too (src\core\addons.cpp)
- Tidy the changelog (CHANGELOG.md)

### Fixed
- VanaCore App: profiles, servers and accounts should no longer go missing from their lists. A list was taken out and written back a key at a time, so a save cut short or refused left part of it; a second App window saved the lists as it had first loaded them; and a file another program held was read as empty, then saved so. Each list is now one write, whole or not at all, under the lock the game's own writes take, a list that couldn't be read is never saved over, and one another window has changed is loaded again at the next click (app\dll\ini_file.cpp, app\dll\ini_file.h, app\dll\home.cpp, app\dll\home.h, app\dll\home_pages.cpp, app\dll\home_servers.cpp, app\dll\VanaCoreApp.Dll.vcxproj, app\README.md)
- A d3d8.dll left in the FINAL FANTASY XI folder, dgVoodoo's say, is no longer loaded into the game: [graphics] d3d8.ignore, on by default, and in VanaCore App as Settings > Graphics > Ignore other d3d8.dll files. FFXiMain.dll asks for d3d8.dll by name and Windows looks in its folder first, so one there ran in the game with every renderer, VanaCore's own too. Windows' own is loaded beforehand and the game is given that one; the file isn't touched, and DXVK's is still loaded with renderer=d3d8 (src\core\stray_d3d8.cpp, src\core\stray_d3d8.hpp, src\core\graphics.cpp, src\core\VanaCore.Core.vcxproj, app\dll\home_settings.cpp, docs\reference.md, vanacore.example.ini)
- The game's menus should no longer go under an addon's window, VanaMaps' minimap say, where they also touch /vana or its minimized tile. A game window that met one of VanaCore's own was left where the game drew it, under the addon's too. It now goes on top like any other, and VanaCore's own windows, their popups and tooltips are drawn again over it and keep the mouse there (src\core\gameontop.cpp, src\core\gameontop.hpp, src\core\gui.cpp, src\core\gui.hpp, src\core\overlay.cpp, src\core\raise.hpp, docs\addons\06-drawing.md, docs\html\index.html)
- A big mount or monster should no longer stand in pieces on snow with Sink into snow on: a Morbol mount's legs and tentacles hung apart from its body. Sinking lowered each piece of a model by whoever stood nearest to it, within 2.2 yalms, so the pieces that reach further stayed up while the body went down, or went down by a neighbour's amount. The game's draw of a model now says whose it is, a mount's being its rider's, and all of it is lowered by the same (src\core\modelcasters.cpp, src\core\modelcasters.hpp, src\gfx\d3d8_snowfall.h, src\gfx\native\native.c, src\gfx\snow.c, src\gfx\snow.h, src\gfx\vanacore_gfx.h)
- The game's own screenshot key should no longer freeze the game where PlayOnline's ScreenShots folder is missing. The game makes pub\homeNN\open\ScreenShots\FinalFantasyXI\ with one CreateDirectoryA, which can't make the folders above it, then waits in a loop for PlayOnline's listing of ScreenShots to find something; with that folder missing the listing never does and the game stops for good. The game's CreateDirectoryA now makes any missing folders above the one it asks for and tries again, and says so once in the log (src\core\screenshot.cpp)

## 0.9.82

### Fixed
- Fights with very many glowing effects at once, such as a boss's pillars, should no longer drop the frame rate as far on Direct3D 12. Each of the game's additive effects is drawn again for the light it gives and twice for the reflections, each over much of the screen, and at a pillar pulse that filled the graphics card: 17 ms a frame to 72, and 104 at worst. With more than 256 of them in a frame, those copies are now drawn at half their size each way, a quarter of the pixels, until 30 seconds after the last such frame. They are only read blurred or by a ray, and the game's own effects are drawn as before. The smaller light targets are tested against the scene's depth made as small (src\gfx\gfx_d3d12_many.h, src\gfx\gfx_d3d12.c, src\gfx\gfx_d3d12_mobatch.h, src\gfx\gfx_d3d12_rtfx.h, src\gfx\gfx_d3d12_slight_hlsl.h, src\gfx\VanaCore.Gfx.vcxproj, docs\reference.md)

## 0.9.81

### New
- Macros written for Windower can now run commands with /console, such as /console exec BLU/ws.txt and /console send @others follow Name, with Client > Commands > "/console <command> runs it, as in Windower" on (off by default), and the /vana window's Console button now works with /console switched off. Windower takes //, /con and /console for the same thing, while VanaCore's /console opened the console or looked for an addon of that name. With the switch on, the line becomes //<command> in the same place, before anything else sees it, so a macro's lines keep their order and an alias can follow it; /console alone, on, off, clear, all and help stay the console window's. The button runs /vana console, which can't be switched off (src\core\console.cpp, src\core\console.hpp, src\core\chat.cpp, src\core\chat_raw.h, src\core\cmdhelp.cpp, addons\vanacore\vana\data.lua, addons\vanacore\vana\vana.lua, docs\reference.md, vanacore.example.ini)

### Changed
- Bars (the Windower addon) is now split into its own elements in the HUD Manager's Addon View and Addons > Layout, each with its own box, place and scale: Target, Sub Target, Focus Target, Self Action, HP, MP, TP, Pet, XP, Party Actions, Aggro List and Chat, with All moving and scaling the lot together. Everything it drew was one box round its furthest corners, so no bar could be moved or scaled without the others. Each text and picture is given its part by the name Bars' own globals have for it, and a part's place and scale go on top of the whole's, so a layout set before still holds and Addon Scale keeps stacked bars off each other. Importing or copying a layout, undo and /vana reset ui place the whole first, then its parts (src\core\lua\compat\windower.lua, src\core\lua_api.cpp, src\core\ui.cpp, src\core\ui.hpp, src\core\layout.cpp, src\core\layout.hpp, src\core\objectscale.cpp, src\core\objectscale.hpp, addons\vanacore\vana\vana.lua, addons\vanacore\vana\data.lua, addons\vanacore\vana\copy.lua, addons\vanacore\vana\share.lua, addons\vanacore\apiexplorer\reference.lua, docs\reference.md, docs\addons\06-drawing.md, docs\addons\15-api-reference.md)
- The /vana window's Game Options and Graphics lists are now in sets with a line between them, rather than in one run: Windows, Chat, Menus, Buttons, Party / Alliance and Inventory together, then the rest by name; DLSS / FSR, Shadows, Lighting, Ambient Occlusion, Reflections and Bounce Lighting together, then Draw distance, Depth of Field, Height Fog and God Rays, then the rest by name (addons\vanacore\vana\vana.lua)

### Fixed
- The menu's hand cursor should no longer flicker between two places with flat, padded buttons, and now stands beside the Action Menu's buttons too rather than on their labels. The hand is an animation of six shapes, and its shape was read once before the window was drawn, so it went back to the game's place each time the frame changed; it's now read from the cursor's own piece as it's drawn. The button it stands on is read from the window, not noted as the button is drawn, which the Action Menu's never were (src\core\buttonfit.cpp, src\core\buttonfit.hpp, src\core\buttons.cpp)
- Clothing should no longer flicker through itself on characters, such as the cloth under a collar, far from the middle of a zone (issue 102). A character's vertices are in the world already, so its depth was worked out from numbers in the hundreds, and its two halves (z and w) each rounded their own way: up to 1 to 2 cm at 10 yalms, another amount at each vertex and each frame, which is more than lies between two layers of cloth. Both are now worked out from the one distance from the camera, so they round alike. The sun's maps and the water's mirror keep their own (src\gfx\d3d8_build.h, src\gfx\gfx.h, src\gfx\gfx_hlsl.c, src\gfx\test\d3d8_test.c, src\gfx\test\d3d8_test_depth.h, CONTRIBUTORS.md)
- Characters should no longer blink with the Windower addon DressUp's blink prevention on (issue 103). A mob's models list gave each piece of gear with the slot the game keeps in its top four bits; Windower gives it without, and DressUp adds the slot back itself, so every look packet it changed came out different from the look on screen and the character was drawn again. The list is now filled as LuaCore.dll fills it: the slot's bits taken off, and an NPC's list ended at its first empty slot; a player always has all nine, as a hidden head is sent as 0 (src\core\lua\compat\windower.lua, docs\windower-api.md)
- A scaled addon's bars and text should no longer move when another of its elements shows or goes, such as Bars' pet and experience bars as its target bar comes up, or Trust's (issue 104). With a Scale of its own or an Addon Scale, everything an addon had on the screen was scaled from one point, the top-left corner of all of it, so a new element further up or left moved that point and all the rest with it. What sits side by side, such as a bar with its text and icons, is now scaled together from its own corner and stays there for as long as any of it shows; what is elsewhere on the screen is scaled where its addon put it, so elements far apart may sit in a different place than before. The Addon Scale's fit to the screen goes by each of these too, not by all of the addon's at once. Ashita addons' and plugins' fonts and primitives were scaled the same way and are fixed with it, and the mouse finds and drags each one where it's drawn (src\core\objectscale.cpp, src\core\objectscale.hpp, src\core\layout.cpp, src\core\layout.hpp, src\core\ui.cpp, src\core\ui.hpp, src\core\addons.cpp, src\core\compat\ashita\fonts.cpp, src\core\compat\plugin_move.cpp, src\core\compat\plugin_move.hpp, src\core\VanaCore.Core.vcxproj, docs\reference.md)

## 0.9.80

### Changed
- The Lamp Lights distance reads its fade steps' distances from the effect scripts byte for byte, rather than through a float pointer cast from the script's whole-number words, which cppcheck reports as an invalid pointer cast. No change in game (src\core\distance.cpp)
- True Font button labels too long for their button, such as "Mog Wardrobe 5" in a font wider than the game's, are now drawn smaller so they end inside it, and with flat buttons the menu's cursor and frame now follow the button padding. A label laid in a font wider than the game's ran past its button's right edge; each button now tells True Font where its room ends, and a label that would run past it is drawn up to 15% narrower, then smaller, down to half the font's size. With buttons.padding.x the box reached past the cursor, which stood on the label's first letter, and boxes padded past the window stood out of its frame: the cursor now moves left with the box or the label, and the frame is drawn larger by the padding on each side its buttons stand near, its title moving up with it. Only the drawing changes; the window's own place and size stay the game's (src\core\buttonfit.cpp, src\core\buttonfit.hpp, src\core\buttons.cpp, src\core\buttons.hpp, src\core\labeltext.cpp, src\core\VanaCore.Core.vcxproj, src\gfx\d3d8.h, src\gfx\d3d8_chatfont.h, src\gfx\d3d8_chatfont_labels.h, src\gfx\native\native.c, src\gfx\vanacore_gfx.h, addons\vanacore\vana\data.lua, docs\reference.md)
- The main menu and other buttons switched to True Font in Game Options > Buttons now keep their font with Disable True Font on, instead of going back to the game's letters. Disable True Font turned off every interface area, the buttons' fonts among them, though their switches are on the Buttons page rather than True Font's. A buttons font set there (buttons.font, mainmenu.font, action.font, or buttons.font for a tab following it) now stays on; one only following Menus' switch still goes off with the rest, and the panel's switch shows which (src\core\chatfont.cpp, addons\vanacore\vana\data.lua, docs\reference.md)

### Fixed
- The game should no longer close at the first warp or zone change after logging out to the character select and back in with addons that send packets, such as trove or BenUI. Packets that addons added while at the character select, where nothing is sent, all went out in the first buffer after logging in again; the game's encrypt copies that buffer into its own before checking the size when no key is set yet, so a buffer past its room overwrote what followed it and the next zone change crashed. Each buffer now takes only as many added packets as the game's room holds, less its checksum, and the rest wait for the next (src\core\packets.cpp)

## 0.9.79

### Fixed
- Windower addons should no longer print "Unknown command" in the chat log for a // command meant for an addon or plugin that isn't loaded, such as XivUI's //ffxidb at every login and zone change: a // command nothing takes is now dropped without a word, as in Windower, and the log names each one once. XivUI moves the FFXIDB plugin's window aside with "ffxidb pos" whenever it shows or hides its UI, whether FFXIDB is loaded or not, and Windower's console says nothing for a command nothing takes. A / command nothing takes still goes to the game (src\core\addons.cpp, src\core\lua\compat\windower.lua, docs\addons\02-events.md, docs\addons\05-chat-and-commands.md, docs\ashita-windower-compat.md, docs\html\index.html)

## 0.9.78

### Fixed
- Windower addons such as XivUI should no longer show small black boxes where a text has nothing in it, such as beside the active hotbars with XivUI's hotbar numbers turned off: a Windower text object with no text (empty, or colour codes only) is no longer drawn, its background included, as in Windower. A VanaCore text box with no text is one space wide, so its background was drawn; XivUI makes each hotbar's number text empty while the numbers are off and still shows it on every bar in use (src\core\lua\compat\windower.lua, docs\windower-api.md)

## 0.9.77

### Fixed
- Scrolling or clicking on an addon's own window, such as Windower's Chronicle, should no longer also zoom the camera or open the game's menus: the mouse's handling now runs as the game's message loop takes each message from the queue, and a message an addon, plugin, bind, /freecam or a modal window keeps is made WM_NULL there. FFXiMain's loop hands every press, release and wheel turn to the game's mouse before it dispatches the message, so what the window procedure kept had already reached the game. Windower asks its addons at the same point, in a WH_MOUSE hook (src\core\input.cpp, src\core\window.cpp, src\core\window.hpp, src\core\window_mouse.h, src\core\VanaCore.Core.vcxproj)

## 0.9.76

### New
- Nameplates: the new adventurer ?, mentor, the game's GM icon and a server's own icons by a name (CatsEyeXI's wings and Crystal Warrior) can be moved and sized, with an Other icons row (nameplates.other.x, .y and .size; the game's place and size unless set). They had no settings since the pearl's were kept to the pearl, the bazaar bag and a staff GM picture. In /vana > Graphics > Nameplates > Positioning each part is one line of X, Y and Size with the values under the tracks, as the HUD Manager's X, Y and Scale, one reset at the line's end; the Pearl row is now Icons (it sets the pearl, bag and GM icon together) and Character Only reads Apply to Characters only (src\core\nameplates.cpp, src\core\nameplates.hpp, src\core\graphics_names.h, addons\vanacore\vana\data.lua, addons\vanacore\vana\vana.lua, docs\reference.md, vanacore.example.ini)

### Changed
- Settled snow can be dimmer at night than by day: Snow Effects' Brightness is now two pins, the night's and the day's (weather.snow.brightness.min and .max, 1 and 1.25 by default), and the snow brightens from 05:30 to 06:40 and darkens from 18:00 to 19:00 by the game's clock, VanaCam's Time of Day too. The one brightness before was the same at night, so snow glowed white in the dark. An old weather.snow.brightness becomes the day's (src\core\graphics_weather.h, src\core\registry.cpp, src\gfx\d3d8.h, src\gfx\d3d8_snowfall.h, src\gfx\d3d8_weather.h, src\gfx\native\native.c, src\gfx\vanacore_gfx.h, addons\vanacore\vana\data.lua, docs\reference.md, vanacore.example.ini)

### Fixed
- Addons that show the game's text, such as Balloon, should no longer garble a player's name in emotes ("·ekien·looks at" for "Vekien looks at"): the game's 7F marks around a name (7F FC, 7F FB) are left out when its text is turned into Unicode. Read as Japanese text, each mark's second byte took the letter after it as a pair. A 7F with a plain ASCII byte after it (a prompt) stays as it was, as addons take those out themselves (src\core\gametext.hpp)
- True Font chat lines should no longer run over the next coloured word: a run of chat text drawn longer than the game laid it has its letters drawn closer (at most 1.5 pixels each) to fit, its soft shadow spaced the same. The game lays a row by the font's widths rounded to whole units, each letter up to half a unit short, while a run drawn whole keeps the font's own widths, so "synthesized an " came out 4 units longer than laid, over the space before the item's name in its own colour (src\core\listtext.cpp, src\core\chatfont.hpp, src\core\chatfont_whole.h, src\core\chatline.cpp, src\core\textshade.hpp)
- Under Wine and Proton without Microsoft's d3dcompiler_47 the game should no longer slow to a stop about 20 minutes in: the scene effects' shaders are taken from the disk only and never compiled with Wine's own HLSL compiler, so with none on the disk the scene effects are off (no shadows, occlusion, colour grade or zone lines) and the log says to put Microsoft's compiler in the prefix (winetricks d3dcompiler_47, protontricks under Proton). Wine's compiler never finished those shaders in any log, and ground at them in the background until the game ran at 1 to 4 FPS and stopped, again at every start and from nothing at every new version (src\gfx\gfx_shared.c, src\gfx\gfx_shared.h, src\gfx\gfx_shadercache.h, src\gfx\gfx_d3d11.c, src\gfx\gfx_d3d12.c, docs\reference.md)
- Far lamps are lit: a new Lamp Lights slider in /vana > Graphics > Draw distance sets how far away lamps' flames show, and with them their light, in yalms (Game, the game's own 30 to 40, up to 150). Lamps no longer go dark past 40 yalms and flicker back on as you walk up. The game fades each copy a lamp's effect makes by its distance from the camera, from the effect's file (Lower Jeuno's lamps from 30 to 40 yalms, 35 to 40 by the Auction House), and a copy is drawn once before that fade runs, so a far lamp showed its flame for one frame about every half second and looked unlit even with Effects raised. The effects that fade so (a step 0x2E or 0x48 in their script) now go by Lamp Lights for both how far they play and where their fade ends; Effects covers the rest (fountains, smoke, crystals' glow). Lamp lights are also found and lit out to 150 yalms (90 before), and the zone's own lights past their 24 places take the Lamp Count places no flame holds, so Lamp Count Max lights more of a town's lamps (src\core\distance.cpp, src\core\distance.hpp, src\core\graphics.cpp, src\gfx\d3d8_lamps.h, src\gfx\gfx_d3d12_lights.h, src\gfx\gfx_shared.c, src\gfx\gfx_shared.h, addons\vanacore\vana\data.lua, docs\reference.md)

## 0.9.75

### Fixed
- Addons should no longer be squashed or tiny when the game window opens on a second monitor of another size: the game's resolution, when it's auto or not set, now comes from the monitor the window opens on (where [window] position or the last place puts it) instead of the main one. A window kept on a 1920x1080 monitor beside a 3840x1200 main one drew the game at 3840x1200 stretched into the window, so Ashita addons, which draw in the game's pixels, came out narrow and small, and setting 1080p only lasted until the next start. Windows' own exclusive full screen still takes the main monitor (src\core\registry.cpp, src\core\registry_monitor.h, src\core\VanaCore.Core.vcxproj, docs\reference.md)

## 0.9.74

### Fixed
- Windower addons that log in for you at the title screen (AutoEnterKey and the like) should work again: Windower's setkey, keyboard_blockinput and mouse_blockinput commands now do what they do in Windower, typed as /setkey (or //setkey) or from an addon's send_command. setkey <key> [down|up] holds a key down in the game's keyboard until it's let go, by Windower's own key names; keyboard_blockinput keeps the player's keyboard from the game, only setkey's keys reaching it, and mouse_blockinput the mouse (Alt+F4 still closes the game). VanaCore had none of them, so an addon's Enter presses at the title screen did nothing. Taken from Windower's Hook.dll: its key name table, the held keys ORed into each keyboard state read (copied over it while blocked), buffered key presses dropped while blocked, and its on/off word (none switches, 1 or true is on). A Windower addon that unloads lets go of the keys it held and the blocks it set. An addon boot.txt loads after the login (Load addons after character login) is told at its load that it's at the title screen, as on Windower; the keys it presses from those load handlers are left out, so it doesn't press Enter in the world. An addon unloading itself never changed boot.txt (only a typed /addon unload does) (src\core\compat\windower\keyboard.cpp, src\core\compat\windower\keyboard.hpp, src\core\console.cpp, src\core\plugins.cpp, src\core\plugins.hpp, src\core\cmdhelp.cpp, src\core\lua\compat\windower.lua, src\core\VanaCore.Core.vcxproj, docs\reference.md, docs\windower-api.md)

## 0.9.73

### Fixed
- Windower's Timers plugin should no longer label its bars "Unknown": spells, abilities and buffs get their names again. Windower plugins read Windower's resources from <Windower>\res (Timers: spells.lua, job_abilities.lua, buffs.lua; SSOrganizer: zones.lua, servers.lua), which VanaCore's folder doesn't have, and only plugins\ was redirected. A read there that VanaCore's own res\ lacks now comes from addons\windower\res, else from the copy VanaCore carries for Windower addons (addons\vanacore\libs\windower\res); only reads are sent there (src\core\compat\windower\host.cpp, src\core\compat\windower\host.hpp, docs\ashita-windower-compat.md, docs\reference.md)
- Demo Showcase, under /vana > Client > Developer after AI MCP, shows off VanaCore while you play, on your screen only: a 24 Hour Timelapse (a whole Vana'diel day in a minute, the sun moving smoothly), Night, Snow lying at once, Settling Snow building up from bare ground, Rain and Puddles, a Weather Tour through nine weathers and a Camera Orbit round your character, with Stop all. Stopping one, or switching it off, puts back the weather, held hour and free camera as they were, and the demo's snow goes at once. The weathers are shown as a Weather preview with the zone's sky, fog and light, and as named whatever the weather, rain and snow settings say; a new session-only key, [graphics] weather.snow.now, lays the settled snow whole at once or starts it from bare ground. The held clock now takes part minutes, so the timelapse's sun doesn't step (addons\vanacore\vana\demo.lua, addons\vanacore\vana\data.lua, addons\vanacore\vana\vana.lua, addons\vanacore\vana\draw.lua, addons\vanacore\freecam\daytime.lua, src\core\graphics_weather.h, src\core\ini.cpp, src\gfx\d3d8.h, src\gfx\d3d8_snowfall.h, src\gfx\native\native.c, src\gfx\vanacore_gfx.h, docs\reference.md)
- Discord status has its own page, /vana > Client > Discord (/vana discord), with a live preview of what your Discord profile shows and a Layout to pick what goes where. Title, Line 1 and Line 2 each show your character's name, jobs, jobs without levels, zone, party size (Solo, Party 3/6, Alliance 12/18), server, your own text or nothing, two side by side on each line. The defaults show what it did before: the name and jobs, then the zone. The preview says whether it's showing, off, looking for Discord or taken by another of your characters. The Discord settings moved there from Client > VanaCore, and name=0 still leaves the name out until Line 1 is picked. The profile showed a fixed name, jobs and zone; the preview draws the same lines VanaCore sends, through vana.discord.preview() (src\core\discord.cpp, src\core\discord.hpp, src\core\lua_api.cpp, addons\vanacore\vana\data.lua, addons\vanacore\vana\vana.lua, addons\vanacore\vana\draw.lua, addons\vanacore\vana\discord_catseyexi.png, docs\reference.md, vanacore.example.ini)

## 0.9.72

### Changed
- VanaCore App 0.1.25
- VanaCore App: the Discord button on a retail profile opens the server's current invite (app\dll\home_pages.cpp)
- Lamp Lights are 1.5 and Lamp Light Reach 15 by default, where they were 2 and 20. A setting of your own stays as it is (src\gfx\gfx_d3d12.c, addons\vanacore\vana\data.lua, docs\reference.md, vanacore.example.ini)
- Every game window can be put where you want it and goes back there for its character. Arrange windows, in /vana > Graphics > Display, opens a map of the monitors with each running game's window on it: drag them, size them, nudge them with the arrow keys, type an exact place, or lay them all out at once side by side, stacked, in a grid or with one big. Position's Remembered keeps a place and a size for each character, where there was one for all of them, so several games took each other's. Addons have vana.clients.place and each monitor's area less the taskbar (addons\vanacore\vana\windows.lua, addons\vanacore\vana\vana.lua, addons\vanacore\vana\hud.lua, addons\vanacore\vana\vana2.lua, addons\vanacore\vana\data.lua, src\core\window_places.h, src\core\window.cpp, src\core\window.hpp, src\core\settings.cpp, src\core\lua_api_clients.h, src\core\lua_api.cpp, docs\reference.md, docs\addons\12-system.md, docs\addons\15-api-reference.md, addons\vanacore\apiexplorer\reference.lua, vanacore.example.ini)
- Key remappers and hotkey programs started before the game, PowerToys and AutoHotkey among them, work in game. The game sets a low-level keyboard hook and also reads its keyboard as raw input, and Windows then calls none of that program's hooks with it in front and ends the chain there, so every hook set earlier got no keys. The game's hook, which did nothing then, is taken off once raw input is seen; under Wine it stays (src\core\input.cpp, src\core\input_rawhook.h, docs\reference.md, vanacore.example.ini)
- A main menu button of your own can go under any of the game's: Place under, in /vana > Game Options > Menus > Custom Buttons, on either page. They could only go at the bottom of page 1. Page 2 grows for the ones placed there, as page 1 does. In the settings file the place follows the name, Name@log_out=/command (src\core\singlemenu.cpp, src\core\singlemenu.hpp, src\core\menubuttons.cpp, src\core\menubuttons.hpp, src\core\sortorder.hpp, src\core\lua_sort.cpp, addons\vanacore\vana\data.lua, docs\reference.md, docs\addons\07-game-interface.md)
- No snow falls or settles in a Mog House (issue 100). Its zone and weather are its city's, so the city's snow fell and lay inside it. None falls in its rooms and none settles in any of them or on the patio; the city's lies as it did on going out (src\core\graphics.cpp, src\gfx\d3d8.h, src\gfx\d3d8_sun.c, src\gfx\d3d8_sun.h, src\gfx\d3d8_snowfall.h, src\gfx\d3d8_weather.h, src\gfx\vanacore_gfx.h, docs\reference.md)
- A wall lamp's glow keeps its brightness as you walk up to it (issue 100). An effect within a few yalms of a character was taken for a spell on them and lit at a spell's lower strength, so a lamp's halo dropped in one frame as the player came near and came back as they left. An effect at one of the places the zone's own file, or a house's, has one is the zone's now (src\gfx\d3d8.c, src\gfx\gfx_shared.c, src\gfx\gfx_shared.h, src\gfx\native\native.c, src\gfx\vanacore_gfx.h, src\core\zone_casters.cpp, vanacore.example.ini)
- Every character and NPC in view is drawn with the free camera on, and with Characters shown at once over 50. The game draws no more than the nearest 25 to 50 models a frame, NPCs counted, whatever the server sends, so a city full of recorded NPCs in VanaCam had names standing over nothing and its far trees and guards gone. That limit is lifted there, and addons can set one of their own for the free camera with vana.camera.models (src\core\crowd.cpp, src\core\crowd.hpp, src\core\lua_api.cpp, docs\reference.md, docs\addons\15-api-reference.md, addons\vanacore\apiexplorer\reference.lua, vanacore.example.ini)
- Other addons' buttons, text boxes and drop-downs work while a window that stays on top is up, Balloon's in a cutscene for one. Such a window asks for the focus every frame, and ImGui lets go of whatever is pressed in another window when the focus moves, so no click ever finished. While another window is in use it's only brought to the front now; a window that asks for the focus once, as it opens, still gets it (src\core\layout.cpp)
- The mouse clicks where a replacement cursor's finger points. Some cursor packs for the game folder leave the click point of their hand (mousenor.ani, mousehit.ani) at the picture's top-left corner with the hand drawn further in, so clicks landed up and to the left of the fingertip, 12 pixels at Windows' 150% scaling, and the screen's top and left edges couldn't be reached. VanaCore loads such a file with its click point on the fingertip and says so in the log; the game's own cursors and the files themselves are left as they are (src\core\gamecursor.cpp, src\core\gamecursor.hpp, src\core\window.cpp, docs\reference.md)

### Fixed
- Addon Scale makes every addon and plugin bigger or smaller at once, at the top of the HUD Manager's Addon View (/hud addons), 0.25 to 4 and 1 by default. Most addons draw at a fixed size, tiny on a big screen, and each had to be scaled by itself. Each one's own Scale works on top of it. Nothing is made bigger than the screen, what sits at the right or bottom edge grows in from it, and 1 puts everything back as it was; an overlay over the whole screen keeps its size, as do /vana and the HUD Manager (src\core\layout.cpp, src\core\layout.hpp, src\core\compat\ashita\d3dx.cpp, src\core\compat\ashita\fonts.cpp, src\core\dllmain.cpp, src\core\overlay.cpp, src\core\lua_api.cpp, addons\vanacore\vana\hud.lua, addons\vanacore\vana\data.lua, addons\vanacore\apiexplorer\reference.lua, docs\reference.md, docs\addons\06-drawing.md, docs\addons\15-api-reference.md, docs\html\index.html, vanacore.example.ini)
- Client > Characters lists the characters in the game now, and none goes missing from it. Every game on the PC reads and writes the same list, so two that logged in or zoned together could lose one's change; the list is held while a game changes it, a file that can't be read is never written over, and a character in the game but not in the list is put back. Those not in the game aren't shown and take no copies, and have their place and group again when they're back (addons\vanacore\vana\characters.lua, addons\vanacore\vana\copy.lua, addons\vanacore\vana\data.lua, src\core\clients.cpp, src\core\clients.hpp, src\core\lua_api_clients.h, src\core\lua_api.cpp, docs\reference.md, docs\addons\12-system.md, docs\addons\15-api-reference.md, addons\vanacore\apiexplorer\reference.lua, vanacore.example.ini)
- Hide Geomancer bubbles is a new switch in /vana > Graphics, off by default: the bubbles that Indi- spells put round a character and Geo- spells round a luopan aren't drawn, anyone's. The luopan stays and can be targeted, and the spells work as they did. The step that writes over the game's code is one function in scan.hpp now, where packetflow.cpp and framepacing.cpp each had a copy (src\core\geobubbles.cpp, src\core\geobubbles.hpp, src\core\graphics.cpp, src\core\overlay.cpp, src\core\scan.cpp, src\core\scan.hpp, src\core\packetflow.cpp, src\core\framepacing.cpp, addons\vanacore\vana\data.lua, docs\reference.md, vanacore.example.ini)
- Dragging with the left mouse button no longer walks your character by default, and never does while Shift is held, whatever the setting. Shift and a left drag move an addon's window, text or picture, and the character walked off under it (issue 86). /vana > Game Options > Settings > Disable left click character movement, off, gives the game's walk back (src\core\mousewalk.cpp, src\core\mousewalk.hpp, addons\vanacore\vana\data.lua, docs\reference.md, vanacore.example.ini)
- The hills over King Ranperre's Tomb no longer hang through its tunnels' ceilings. The zone marks the tunnels' small lamps as far scenery, so three of its four tunnels passed for outdoors and the far hills were drawn in them. Only a big far piece counts there now, and nothing past a tunnel's own list is drawn from inside it (src\core\distance.cpp)
- Snow and rain reach the bridges between Southern San d'Oria's walls, and the snow along walls no longer comes and goes with the camera's height. The shelter from them took the towns' invisible ceilings, there to keep people in, for roofs; only a surface with something drawn at it shelters now. A lone surface counted as a roof only with the camera under it, and no longer goes by where the camera is (src\gfx\d3d8_rain.h, src\gfx\d3d8_rain_ground.h, src\gfx\d3d8_weather.h)
- True Sky no longer drops to the game's plain sky for a frame as the camera turns (issue 100). It was given up for the frame whenever the world drew anything before the game's sky dome, which happens at some camera angles. The dome is taken wherever it comes among the world's draws now, and the sky goes behind what was drawn before it (src\gfx\sky.c, src\gfx\sky.h, src\gfx\d3d8.c, src\gfx\d3d8_skyhook.h)
- A shadow no longer vanishes when what casts it leaves the picture (issue 100). The game draws no model that's off the screen or behind the camera, and the sun's shadows are made from what it drew, so the shadow of a character, an NPC or an event's tree standing just out of view went in plain sight. Such a model is drawn for its shadow alone while the shadow reaches the view (src\core\modelcasters.cpp, src\core\modelcasters.hpp, src\core\casters.cpp, src\gfx\gfx_shared.c, src\gfx\gfx_shared.h, src\gfx\gfx_d3d11.c, src\gfx\gfx_d3d12.c, src\gfx\gfx.h, src\gfx\vanacore_gfx.h, src\gfx\native\native.c, docs\reference.md)
- Windower Addon: Treasury. Its lot and pass commands no longer stop with a Lua error (issue 99). A party member from windower.ffxi.get_party had no lots table, which Windower always gives: each member's lot on every treasure pool slot, or 'pass'. The pool itself also has what dropped before an addon first asked for it, read from the game's own. VanaCore addons get both: vana.game.treasure() and the party members' lots (src\core\lua_api_treasure.h, src\core\lua_api.cpp, src\core\game.cpp, src\core\game.hpp, src\core\compat\ashita\memory.cpp, src\core\compat\ashita\host.hpp, src\core\lua\compat\windower.lua, docs\windower-api.md, docs\addons\04-game-data.md, docs\addons\15-api-reference.md, addons\vanacore\apiexplorer\reference.lua)

## 0.9.71

### Changed
- The manual says what to do when the game finds no controller with Steam Input on: Steam hides the real one behind its own, so pick Steam's in /vana > Client > Gamepads, or turn Steam Input off for the game. It also says that Steam counts PlayOnline's screens as playtime with retail.admin=0, where it said only the game's time is counted (docs\reference.md)
- A Mog House's patio is lit as the outdoors it is, and turning Adjust Indoor & Dungeon Lighting off gives a Mog House the game's own light. The zone-in packet flags the patio as the Mog House too, so it got the rooms' darker light, no sun's shadows and no night; it counts as outdoors now where its DAT says the sky lights it, or once its sun is seen moving with the clock. With the switch off a Mog House went to the darkest there is, as the step that makes it darker than other indoor places was still taken; nothing is taken then. The rooms look the same with the switch on (src\core\graphics.cpp, src\gfx\d3d8_sun.c, src\gfx\gfx_dispatch.c, src\gfx\gfx.h, docs\reference.md)

## 0.9.70

### New
- The river in Carpenters' Landing is drawn with VanaCore's water. It's a few nearly clear sheets over a bed painted as water, with nothing in the game's files to tell it as a river, so the custom water left it as it was and the settling snow lay on the bed under it. A zone in water_zones.json can now give its river's level, and the water is laid at it over the whole bed, in place of the game's sheets and with no snow on the bed (src\gfx\d3d8_water_river.h, src\gfx\d3d8_water.h, src\gfx\d3d8_water_bake.h, src\gfx\d3d8_water_level.h, src\gfx\d3d8.h, src\gfx\native\native.c, src\gfx\vanacore_gfx.h, src\core\water.cpp, src\core\water.hpp, addons\vanacore\vana\data\water_zones.json, docs\reference.md)
- VanaCore App: every private server account has its own settings, and Graphics is on each account's and profile's own page in place of a tab. A server's accounts all shared its one vanacore.ini, so a change for one changed them all, and the Graphics tab didn't show whose graphics it changed. An account's settings file is now servers\<id>\vanacore.<hash>.ini, named as the CatsEyeXI Launcher names its accounts' and passed to START as --ini: accounts from before start from a copy of the server's vanacore.ini, a new one from the picked account's; renaming an account takes its file along, and deleting one puts it in the Recycle Bin. The server's accounts still load the same addons. The screen button on an account's or profile's row, or Graphics on its Edit page, opens its graphics, written to its own file whichever one is picked, and picking an account shows its settings on the other tabs (app\dll\home_servers.cpp, app\dll\home_pages.cpp, app\dll\home_addons.cpp, app\dll\home_profiles.cpp, app\dll\home.cpp, app\dll\home.h, app\README.md)

### Changed
- VanaCore and VanaCore App releases go to players as soon as they're built and signed, with no approval to give. Each run waited on the production environment until a reviewer approved it, so a release could sit unnoticed as a pre-release for hours. The approve job and the check that a reviewer was set are taken out of both workflows, and publish follows the build (and, for VanaCore, the installer); a dry run or a build still publishes nothing (.github\workflows\release.yaml, .github\workflows\app.yaml, .github\scripts\push_build.py, .github\scripts\bundle_app.ps1, app\README.md, docs\reference.md)
- The snow that settles has a section of its own, /vana > Mods > Snow Effects, after Snow Trails, with a switch on its heading. It was Settling snow, some 25 rows down inside Weather Effects, where it was hard to find. The settings are the same ones, so what's been set stays, and it still needs Weather Effects on, whose snow is what settles (addons\vanacore\vana\data.lua, addons\vanacore\vana\vana.lua, docs\reference.md, vanacore.example.ini)
- Nothing changes in game: eight cppcheck findings in code from the last releases are put right. Steam's two DLLs and the console's handles, which stay open until the process ends on purpose, are kept in variables that say so in place of being let go of unrecorded; a held console line starts with its fields set; the docks' gates have named places; and the augment test says which augment a failing line is of (src\core\steam.cpp, src\core\camera_ships.h, src\core\test\equipaug_test.cpp, src\launcher\prompt.cpp, src\launcher\report.cpp)
- /vana > Addons has Hide Addons during Cutscenes, off by default: what addons and plugins draw is hidden while a cutscene has the camera and comes back as it ends, and takes no mouse or keys meanwhile. Talking to an NPC hides nothing. Keep visible during cutscene, on a right-click on an addon or plugin and in the panel its name opens, leaves that one up; it starts on for fancychat and Balloon, which show the cutscene's words. A cutscene is the game's event flag up and its camera flag down, read each frame: the first alone is any NPC talk, the second alone the Mog House's furniture view too. The settings are [addons] hide.cutscenes, cutscene.addon.<name> and cutscene.plugin.<name> (src\core\cutscene.cpp, src\core\cutscene.hpp, src\core\addons.cpp, src\core\chat.cpp, src\core\gameui.cpp, src\core\gui.cpp, src\core\overlay.cpp, src\core\ui.cpp, src\core\widgets.cpp, src\core\compat, addons\vanacore\vana, docs\reference.md, docs\ffximain-offsets.md, vanacore.example.ini)
- Snow on the dock in Carpenters' Landing lies over all of its deck, in place of bare shapes that moved with the camera. The boards' normals lean far off level at the rim, so the points looked at round each one were taken as off its surface, and the snow as lying on something too thin to hold it. A point on the triangle's own plane counts as on the surface too, and snow on a level face is lit as level, where the deck's triangles came out in two shades (src\gfx\gfx_d3d12_snow_hlsl.h)
- No snow falls or lies on the Phanauet Channel barge any more, whatever the settings. The whole zone slides past the barge, so what had settled didn't stay with what it lay on. The zone joins Qu'Bia Arena among those with no snow of VanaCore's (src\gfx\d3d8_weather.h, docs\reference.md)
- No grass grows in the Phanauet Channel any more. The whole zone slides past the barge there, and tufts stood out on the river beside it. The other boat rides' zones but the Manaclipper's had none already (addons\vanacore\vana\data\grass_dirt.json)
- VanaCore App 0.1.24
- A right-click on an addon in /vana > Addons > List makes a preset with it or adds it to one. Create Preset makes a preset with that addon in it, switched off and named after the addon, and opens the Presets page with its name ready to type over; Add to Preset lists every preset, those the addon is in already ticked, and one that holds now loads it at once (issue 87). Plugins, and the addons CatsEyeXI requires, have no such menu. Each preset's card also has its own id: the page gave them all the same one, so one card's When list could open on the others (addons\vanacore\vana\addonpresets.lua, addons\vanacore\vana\vana.lua, docs\reference.md)
- DLSS 5 is offered on RTX 50 cards only, with an advanced setting, off by default, that has it tried on any RTX card. It was offered on an RTX 40 too, where it never ran: NVIDIA's nvngx_dlssnr.dll 310.8.0 is built for the RTX 50 alone, and NGX refuses it on a 4080 or 4090 ("snippet is using newer GPU arch 1B0 > 190", 0xBAD0000B). On those cards the section in /vana is locked and says it needs an RTX 50; DLSS and frame generation run as before. Advanced DLSS 5 > Allow on any RTX card ([graphics.effects] dlss5_any_card) takes the lock off wherever DLSS runs: if NVIDIA's DLL refuses the card, DLSS goes on alone and the panel says why. VANA_DLSS5_DEVICE_MIN is the one number to lower once NVIDIA's DLL takes the RTX 40 (src\dlss\dlss_ipc.h, src\gfx\gfx_d3d12.c, src\gfx\vanacore_gfx.h, src\core\graphics.cpp, src\core\graphics.hpp, addons\vanacore\vana\data.lua, docs\reference.md, README.md, vanacore.example.ini)

### Fixed
- Dust and sand storms no longer throw square brown pixels past the camera, and wind and gales no longer have pale streaks: both are switched off until they look right. Leaves in the wind are soft shapes now, turning over in the world as they tumble, where they were flat diamonds facing the camera. The grit, the dust and the wind's lines were streaks and fans of plain colour. The weathers have soft sprites of their own now, faded against the scene's depth, and the leaves are drawn with them; the dust and the mist made the same way are in the code but off (WX_DUST 0). The Dust slider is gone from /vana and weather.dust does nothing for now (src\gfx\d3d8_wisps.h, src\gfx\gfx_hlsl_wisp.h, src\gfx\d3d8_weather.h, src\gfx\d3d8_rain.h, src\gfx\d3d8.c, src\gfx\gfx.h, src\gfx\gfx_hlsl.c, src\gfx\VanaCore.Gfx.vcxproj, src\core\graphics_weather.h, addons\vanacore\vana\data.lua, docs\reference.md, vanacore.example.ini)
- A weather kept as a preset in VanaCam can bring its True Sky clouds back with it. True Sky picks each zone's clouds afresh, so the weather and the hour alone gave another sky. vana.graphics.sky_clouds() gives the clouds as they're drawn now, and [graphics] sky.clouds.held shows them again while a weather is held, for the session only. The API explorer's reference is made again from the docs (src\core\graphics_sky.h, src\core\graphics.cpp, src\core\ini.cpp, src\core\lua_api.cpp, src\core\lua_api_mods.h, src\gfx\sky.c, src\gfx\sky.h, src\gfx\native\native.c, src\gfx\vanacore_gfx.h, docs\addons\12-system.md, docs\addons\15-api-reference.md, docs\reference.md, addons\vanacore\apiexplorer\reference.lua)
- With DLSS or FSR on the picture should no longer flip to pale and jagged and back. They and the colour grade run at the first draw that reads the scene, and anything 3D drawn into it after that ended their output, so the frame was shown from the raw scene with neither. An effect drawn late now goes onto the output as well, which is kept; something solid still ends it, but the scene gets its colour grade. And interface drawn from buffers the game keeps is held like the rest, where it ran the upscaler before the scene was all drawn. Diagnostic: up to four lines a session in the vanacore log name what was drawn late (src\gfx\gfx_d3d12_late.h, src\gfx\gfx_d3d12.c)
- The glow round an avatar or a trust is no longer painted over the Mass Grass in front of it, and the avatars in a cutscene should no longer be shaded in flat triangles with hard edges. The glow was laid again over every blade that covered the scene, so a camera down in the grass had the blades before its lens painted with avatars far behind them. Each glow now keeps how far off its body is, and fades out on grass up to a yalm in front of it. And a glowing body went into the world's depth without being handed over as a character, so the sun's shading had no smooth normals for it. It is one now, and casts its shadow with them (src\gfx\d3d8_glow_depth.h, src\gfx\d3d8.c, src\gfx\gfx_d3d12_glow.h, src\gfx\gfx_d3d12.c, src\gfx\gfx_d3d12_floors.h, src\gfx\gfx_d3d11.c, src\gfx\gfx_d3d11_glow.h, src\gfx\gfx_gear.h, src\gfx\grass.c, src\gfx\gfx.h, src\gfx\gfx_backend.h, src\gfx\gfx_dispatch.c, src\gfx\gfx_thread.c, src\gfx\gfx_thread_glow.h, src\gfx\test\gfx_test.c, src\gfx\test\gfx_test_glow.h)
- Settled snow should no longer leave paving and stairs bare in straight-edged patches with the game's Bump Mapping on (issue 98). The snow asks for a surface's smooth normal, and the pieces drawn by the game's Bump Mapping had none there, so it answered no snow. They now mark the stencil while snow lies, and the snow goes by the depth's own slope on them (src\gfx\gfx_d3d12_cmask.h, src\gfx\gfx_d3d12_snow_hlsl.h, src\gfx\gfx_d3d12.c)
- On the Phanauet Channel barge the custom water and the reflections are off, and on every boat and airship only characters cast shadows. The trees going by still cast theirs on the boats: the game sways them by writing their vertices again, so "characters only" took them as characters. And the airships' zones slide past a ship that stays put just as the boats' do, but weren't treated as such. They are now, with the scenery's draw distance still Scenery's there and not Boat rides' (src\core\graphics_rides.h, src\core\graphics.cpp, src\gfx\gfx_d3d12.c, src\gfx\gfx_d3d11.c, addons\vanacore\vana\data\water_zones.json, docs\reference.md, vanacore.example.ini)
- The camera should no longer stop at the unseen gates of the ferry and airship docks either, while no ship is in: Bibiki Bay and Purgonorgo Isle, Aht Urhgan Whitegate, Nashmau, Selbina, Mhaura, the four airship ports and Kazham, as at the barge's landings. Each dock has a box across its jetty's end that the server shuts as the ship leaves, with nothing drawn for it, up to 10 yalms high. The 18 gates are known by their places, from the zones' DATs, so the doors, lifts and steps beside them stop the camera as before, and each is gone past only while its own ship isn't in. The gates still stop you walking off (src\core\camera_ships.h, docs\reference.md, docs\ffximain-offsets.md)
- The camera should no longer be pulled in by nothing at the barge's landings in Carpenters' Landing while no barge is in. Two unseen things stood there. The server shuts a gate across the jetty's end as the barge leaves, a box 10 yalms wide and 10 high with nothing drawn for it, and the camera stopped at it right behind you; and the raft's collision is in the zone all the time, as the ferries' is at their docks, but under a name of its own (jag_k_ikada01), so the camera's check for ships that aren't in didn't know it. While the camera looks for what's in its way it now goes past both with no barge in, at all three landings. What you can walk on is unchanged, the gate still stops you, and with the barge in the camera is as before (src\core\camera_ships.h, src\core\zonefloor.cpp, src\core\zonefloor.hpp, docs\reference.md, docs\ffximain-offsets.md)
- On the Phanauet Channel barge and the other boat rides the river and the banks should no longer drop out into blank grey sheets, and the deck no longer takes reflections and shadows of hills that aren't there. The whole zone slides past a boat that stays put, and two things took it as standing still. The test that leaves out scenery hidden behind what's drawn (occl) tested each piece where the zone's file has it, so what was in plain view came back hidden and was left undrawn: it's off on a boat. And the zone's own meshes, which the sun's shadows, the ray traced reflections and the rain's shelter are worked out from, lay where the file has them too: none are read on a boat, the reflections there are screen space, and characters alone cast shadows as before (src\core\graphics.cpp, docs\reference.md)
- The Phanauet Channel barge, the Manaclipper and the Silver Sea ferries should no longer slow to a crawl and close the game a minute or two into the ride. On a boat the character stands still and the whole zone slides past, and the sun shadows keep each piece of the zone where it was last seen, so they took the passing banks as new pieces every frame. The Selbina, Mhaura and open sea ferries have left the zone's shadows out since that was found on them, by a list of zones these four weren't in. Zones 1, 3, 58 and 59 are now in it: characters alone cast shadows there, and the scenery's draw distance is Boat rides' in place of Scenery's (src\core\graphics.cpp, addons\vanacore\vana\data.lua, docs\reference.md, vanacore.example.ini)
- The game no longer crashes when a big crowd in HD textures fills its memory for models and textures: VanaCore gives it more. The game makes that memory once, as it starts, 192 MB on any PC of today, which is enough for its own 50 characters and its own textures; with Characters shown at once raised to 130 and HD packs it filled up, and a texture that found no room was written to all the same, where every other kind of resource frees some old ones and tries again (issue 97). When an allocation there fails, 64 MB more is now joined on, up to 256 MB in all and only while the game has address space to spare, and the two kinds of texture go back to free old ones and try again as the rest do. vanacore.log says when it grew (Resource memory:). The calls that look after VanaCore's changes to the game each frame are a function of their own in overlay.cpp (src\core\resmem.cpp, src\core\resmem.hpp, src\core\overlay.cpp, src\core\VanaCore.Core.vcxproj, docs\reference.md, docs\ffximain-offsets.md)
- dlss.log says whether DLSS 5 ran, and why not. It starts with the card, its driver and VanaCore's version, and the version of nvngx_dlssnr.dll; each time DLSS is made it says DLSS 5 is running, with its settings (again once they change), or the reason it isn't; and it ends with how many frames went through DLSS and DLSS 5. Some 200 lines NGX writes at every start on every card, which buried the rest, are left to its own nvsdk_ngx.log. The reason shown when NGX refuses DLSS 5 is now the card's, not the "failed to load from cache" line it writes on every card (src\dlss\dlss_helper.cpp, src\dlss\dlss_notes.h, src\dlss\ngx_why.h, src\dlss\VanaCore.Dlss.vcxproj, docs\reference.md)

## 0.9.69

### New
- Settled snow lies better and has new defaults. It spreads in patches as it builds, follows the smooth shape of statues and boulders rather than each polygon, leaves small parts like teeth and claws bare, lies on stairs' treads, and lies on no water, the game's or VanaCore's, while grass in front of water still has it. On the world goes to 2, where Stone Relief's bare stretches and joints fill in, and Stone Relief pattern detail and Stone Relief softness are new (weather.snow.relief.detail, weather.snow.relief.soft). Defaults: Opacity 2, Brightness 1.25, Stone Relief depth 1, pattern size 2.3, depth fade to 79, Tree clearing fade from 55, Path fill time 30 seconds. With Falling snow switched off in VanaCam (weather.snow.force=-1) the game's own falling snow is left out too, not VanaCore's alone (src\core\gamesnow.cpp, src\core\gamesnow.hpp, src\core\graphics.cpp, src\core\graphics_weather.h, src\core\VanaCore.Core.vcxproj, src\gfx\d3d8.c, src\gfx\d3d8.h, src\gfx\d3d8_snowfall.h, src\gfx\d3d8_snowprints.h, src\gfx\d3d8_water.h, src\gfx\d3d8_weather.h, src\gfx\gfx.h, src\gfx\gfx_d3d11.c, src\gfx\gfx_d3d12.c, src\gfx\gfx_d3d12_cmask.h, src\gfx\gfx_d3d12_floors.h, src\gfx\gfx_d3d12_snow_hlsl.h, src\gfx\gfx_d3d12_snowprints_hlsl.h, src\gfx\grass.c, src\gfx\native\native.c, src\gfx\vanacore_gfx.h, addons\vanacore\vana\data.lua, vanacore.example.ini, docs\reference.md)
- Graphics > Lighting has new defaults: Night is Dark at 0.5 (it was Off), Character brightness is 1.5 (it was 1) and Adjust Indoor & Dungeon Lighting is on (it was off), with a notice under it that it costs extra FPS. Portfix's Night lighting (Mods > Portfix) is off by default, with a notice under it that it makes nights very dark and Lighting is where to brighten them. A setting already in the settings file stays as it is. Dark night being on unless set, a file with Bright night on and no word on Dark night has Dark night switched off once ([client] defaults 10), and so has a zone's own lighting saved that way. The Character light chip under Toggles writes 1 for off, its default being 1.5 now (addons\vanacore\vana\data.lua, addons\vanacore\vana\zonelight.lua, src\core\graphics.cpp, src\core\portfix.cpp, src\core\registry.cpp, src\gfx\gfx_dispatch.c, vanacore.example.ini, docs\reference.md)
- Height Fog can start further from the camera, and in Al'Taieu it lies on the floor you walk on, not on the sea's bed under it. Distance from Camera (fog_start, 0 to 100, 0 as before) is new: none of the fog is nearer than that, so the ground round you stays clear at a high Density; the row that had that name was fog_height and is now Distance below Camera. In Al'Taieu the floor is a see-through grid at height 0 and the ground seen is the sea's bed 2 to 8 below it; the fog is measured along the line of sight to what's seen, so a look across the floor ran three to five times further through it to reach the bed than to the floor beside it, and the bed was the fog's colour from 15 yalms out with the grid's lines dark across it. A zone can now have a bottom to its fog (Al'Taieu's is its floor), under which there is none: the bed takes the fog of the floor over it. The composite, the draws after the effects and the sand's pass all go by both; the reflections by the start alone (src\gfx\gfx_shared.c, src\gfx\gfx.h, src\gfx\gfx_d3d12.c, src\gfx\gfx_d3d11.c, src\gfx\gfx_d3d12_rays_hlsl.h, src\gfx\gfx_d3d12_rt_hlsl.h, src\gfx\gfx_d3d12_gear_hlsl.h, src\gfx\gfx_d3d12_water_hlsl.h, src\gfx\gfx_hlsl.c, src\gfx\gfx_hlsl_sand.h, src\gfx\native\native.c, src\gfx\vanacore_gfx.h, src\gfx\test\gfx_test.c, src\core\graphics.cpp, addons\vanacore\vana\data.lua, docs\reference.md, vanacore.example.ini)

### Changed
- Ashita addons' key binds made in Ashita 4.3's form work on the default 4.16 interface, and Shift + left drag moves primitives as well as fonts. statustimers' key navigation made none of its binds: its Bind call has 4.3's two extra arguments (requireInputClosed, requireInputOpened), which landed on 4.16's command and raised "cannot convert 'bool' to 'const char *'", leaving binds silent as well. The keyboard's Bind, Unbind and IsBound now take either version's arguments on either interface, by their count. Fonts and primitives made straight from the managers can be focused and are unlocked from the start, as Ashita's are, so Shift + drag moves them until an addon locks them; primitives could not be dragged at all (src\core\lua\compat\ashita.lua, src\core\compat\ashita\fonts.cpp, src\core\compat\ashita\backend.hpp, docs\reference.md)
- VanaCore App 0.1.23
- VanaCore App gives its shortcut in a Steam library a cover, a header, a logo and a wide picture. At its start it finds the shortcuts made there (Add a Non-Steam Game) to VanaCoreApp.exe or VanaCore.exe in its own folder and puts the pictures beside Steam's, once each: one that's there already is left alone, and one taken away stays away. Steam's own files are only read (app\dll\steam_art.cpp, app\dll\steam_art.h, app\dll\exports.cpp, app\dll\VanaCoreApp.Dll.rc, app\dll\VanaCoreApp.Dll.vcxproj, app\res\make_steam.py, app\res\steam, app\README.md)
- VanaCore App: a retail profile has a PlayOnline Region (North America, Europe or Japan) when more than one PlayOnline is installed, and adding or editing a profile or an account shows its form alone, without the list under it. The region is written to the profile's own settings file ([client] retail.region), which could only be set by hand. Europe's and Japan's slots keep their passwords and One-Time Password keys apart from North America's (VanaCore/PlayOnline/EU/slot <n>, JP/): each PlayOnline has its own member list, and slot 1 of one took the other's password (app\dll\home.h, app\dll\home_pages.cpp, app\dll\home_servers.cpp, app\README.md, src\core\pollogin.cpp, src\core\pollogin.hpp, docs\one-time-password.md, docs\reference.md)
- The Water Shader's reflections are ray traced (DirectX 12, with Reflections > Method at Ray Tracing and World mirror above 0): every level of water shows the shore, walls and trees round it, where only the nearest level did, and sky that's off the screen comes from the sky the camera has seen before, clouds and all, where it was two colours by height. Characters still show in the one mirrored level alone. The water is drawn once more, at Mirror detail's size, for a ray from each of its pixels through the zone's meshes the floors' reflections use, and needs no floor reflections on. The walk through those meshes has a header of its own, shared by both (src\gfx\d3d8_water_rays.h, src\gfx\gfx_d3d12_wrays.h, src\gfx\gfx_hlsl_water_rays.h, src\gfx\gfx_rt_bvh_hlsl.h, src\gfx\d3d8_water.h, src\gfx\d3d8_water_mirror.h, src\gfx\d3d8_water_tris.h, src\gfx\gfx.h, src\gfx\gfx_d3d12.c, src\gfx\gfx_d3d12_floors.h, src\gfx\gfx_d3d12_rt.h, src\gfx\gfx_d3d12_rt_hlsl.h, src\gfx\gfx_hlsl.c, src\gfx\gfx_hlsl_water.h, src\gfx\gfx_hlsl_water_mirror.h, src\gfx\gfx_shared.c, src\gfx\gfx_shared.h, src\gfx\VanaCore.Gfx.vcxproj, addons\vanacore\vana\data.lua, vanacore.example.ini, docs\reference.md)
- True Sky's clear weather has a few big clouds far apart, with open sky between them. It had many small broken ones: the three layers together covered about three quarters of the sky, and turning their cover down hardly changed it. Clear weather now has only the lowest layer overhead, with big heaps here and there over about a sixth of the sky. Other weathers, and the clouds under the Sky zones, are as they were (src/gfx/sky.c, src/gfx/gfx.h, src/gfx/gfx_d3d12_sky.h, docs/reference.md)
- A weather picked by hand has its clouds in a couple of seconds. With VanaCam's Weather or a Weather preview, the game's sky, fog and light changed in about 2.5 seconds but VanaCore's clouds went on easing for some 20, so Sunny still had the last weather's grey clouds over it. They now follow at the game's pace, and as quickly when the zone's own weather comes back; the server's weather changes still ease in slowly (src/core/graphics_weather.h, src/gfx/sky.c, src/gfx/sky.h, src/gfx/native/native.c, src/gfx/vanacore_gfx.h, docs/reference.md)
- VanaCam's weather, snow and time win over /vana's while its camera is on. Its weather is handed over as weather.held (this session only) and shown as it's named in any zone, over a Weather preview, Randomise on zone in, the Weather Effects and snow settings and the clouds' amount: Rain and Squall rain with the Water Shader off too, only snow weathers snow, and Fog is as near as the game's own draw distance puts it. weather.snow.force=1 has snow fall outdoors whatever the weather, for its Falling snow, and -1 has none of VanaCore's fall or lie. /vana's Time of Day stops playing once something else has set the clock (src\core\graphics.cpp, src\core\graphics_rain.h, src\core\graphics_sky.h, src\core\graphics_weather.h, src\core\ini.cpp, src\gfx\d3d8.h, src\gfx\d3d8_weather.h, src\gfx\native\native.c, src\gfx\vanacore_gfx.h, addons\vanacore\freecam\daytime.lua, addons\vanacore\vana\data.lua, vanacore.example.ini, docs\reference.md)
- Settled snow has an Opacity (weather.snow.opacity, 0 to 2, 1 as before; /vana > Mods > Weather Effects). Under 1 it's fainter on the world and on players, and what it lies on shows through, the floor's reflections and Mass Grass's height coming back with it. Over 1 the ground shows less and less, its texture, bumps, paving joints and worn paths, until at 2 none of it is seen under the snow; bare patches under trees and roofs stay bare. Over 1 the snow is lit by how bright the ground round it is rather than by its texture (addons\vanacore\vana\data.lua, src\core\graphics_weather.h, src\gfx\d3d8.h, src\gfx\d3d8_snowfall.h, src\gfx\d3d8_weather.h, src\gfx\gfx.h, src\gfx\gfx_d3d12.c, src\gfx\gfx_d3d12_floors.h, src\gfx\gfx_d3d12_rt.h, src\gfx\gfx_d3d12_snow_hlsl.h, src\gfx\gfx_d3d12_snowprints_hlsl.h, src\gfx\gfx_pom.h, src\gfx\gfx_thread.c, src\gfx\native\native.c, src\gfx\vanacore_gfx.h, vanacore.example.ini, docs\reference.md)
- Rain can be kept out of any weather: rain.force=-1 leaves out VanaCore's rain and the game's own, with the Water Shader off too, and what was wet dries, the sand with it. The sky, the light and the sound stay the weather's. The sand's wetness also goes by rain.force=1 now, as everything else the rain wets does (src\core\graphics_rain.h, src\gfx\d3d8.h, src\gfx\d3d8_rain.h, src\gfx\d3d8_sand.h, src\gfx\vanacore_gfx.h, vanacore.example.ini, docs\reference.md)
- Patch notes for 0.9.66 to 0.9.68 have VanaCam 1.5.0, Auction House 1.3.6 and Party Finder 2.2.4 (docs\patch-notes\0.9.66-to-0.9.68.md)
- Patch notes for 0.9.66 to 0.9.68 in one page, the Vana addons' releases included, to link where they're too long to post (docs\patch-notes\0.9.66-to-0.9.68.md)

### Fixed
- The Mog Garden should be lit as the outdoor zone it is, no longer as a Mog House: midday there looks like midday, with the sun's shadows, and grass, water and floors take it as outdoors too. The server's zone-in packet flags the Garden (zone 280) as a Mog House, and that flag was believed; it's left out for the Garden now. Save for Zone keeps the Garden's lighting apart from the Mog House's, so lighting saved for the Mog House no longer applies there (src\core\packets.cpp, src\core\packets.hpp, addons\vanacore\vana\zonelight.lua, docs\reference.md)
- In Fog, VanaCore's sea no longer ends in a hard line with a flat pale sheet past it, which looked like snow lying on the water. Open water keeps some of its own colour through the fog up to the fog's last 2%, which is at the horizon in other weathers but some 100 yalms off in Fog: with the fog's end well under the horizon it's fogged as the land is (src\gfx\gfx_hlsl_water.h)
- True Sky's clouds are grey in overcast weather (clouds, fog, rain, snow, storms) and no longer white all over: the sun lights next to none of them, their shade is darker, and a veil of cloud behind them keeps the sun's glow and the bright dome from showing through the gaps. The fine lines over the clouds, and the flicker that came with taking them out, should be gone too: each step toward the light has a pattern of its own, where it was made from the view's, and more of the frame before is kept (src\gfx\sky.c, src\gfx\gfx_d3d12_sky.h, docs\reference.md)
- Al'Taieu with the draw distance extended (drawdistance.large_off=0) should run faster: past the game's own distance, pieces narrower than 6% of how far off they are aren't drawn, while the hills, towers and shores are kept. The game draws that zone whole, with no view lists, so every small piece out to the extended distance was drawn: 1,240 in view on average at 5x from the ground, 600 now (src\core\distance.cpp, vanacore.example.ini, docs\reference.md)
- PlayOnline's automatic login should work with the EU PlayOnline too, which is also what Steam installs outside North America. It stopped at the member list there, whatever the profile's slot and password: appEU.dll was turned away on purpose, and the login's keys were only ever sent to a window of the class PlayOnlineUS. EU's appEU.dll 1.18.15f is the US app.dll's code at the same places (one byte of code differs, none the login uses), so it's now taken where app.dll isn't loaded, held to the same checks, and the window may be PlayOnlineEU's. Connect's code is also checked before the One-Time Password field is looked at, which calls into it (src\core\pollogin.cpp, docs\reference.md)
- Weather preview and Randomise on zone in bring the game's own sky, fog and light with them again, not VanaCore's particles alone. The path to the free camera's weather file had single backslashes, which Lua doesn't take, so neither loaded (addons\vanacore\vana\weatherpreview.lua)
- A mouse button should no longer stay held down after a click on one of VanaCore's windows while the PC is busy, as when the shaders compile. VanaCore's mouse hook keeps such a press from Windows and then its release, but Windows doesn't wait for a hook that's slow to answer: the press went on without it, the release was still taken, and the button was down for all of Windows until the next click. The release of a button Windows has down is now always let through, each press starts its button afresh, and the hook's thread runs ahead of the work that slowed it. A release let through this way is a line in the log, 20 at most (src\core\window.cpp, src\core\window_buttons.hpp)
- True Sky's clouds no longer have fine lines woven over them. Each pixel's walk through the cloud starts at its own depth, by a pattern meant to even out over its neighbours and the frames before; the pattern was slid across the screen each frame, the steps toward the light took theirs from a multiple of it, and the smoothing weighed the middle texels more, so part of it was left as lines. It now stays where it is and moves on by the golden section each frame, the light's steps have a pace of their own, and the 3 x 3 texels it's even over are weighed alike (src\gfx\gfx_d3d12_sky.h)
- True Sky's clouds no longer stay in the sky with True Sky switched off. A weather the zone has no sky of its own for borrows one from another zone (Borrowed skies), and VanaCore draws that sky whether True Sky is on or not; the clouds over it went by the Clouds setting alone, so they were drawn too, and the game's own were left out for them. They now need True Sky's own switch as well: with it off the borrowed sky's colours show under the game's clouds (src\gfx\sky.c, src\gfx\sky.h, docs\reference.md)
- Al'Taieu no longer turns solid white with Height Fog on at 06:00 and 18:00. The zone lights something with a glow's light of (2969 10000 5469) from due east, where the sun rises at 06:00 and the moon at 18:00, so the clock took it for the sun or moon and kept it from there on, and the height fog's sun glow laid that colour over the whole world. A light with a channel over 16 gets no vote for the sun now: the sky's own are far under that (Al'Taieu's is 2.56 at its most) (src\gfx\d3d8_sun.c)
- Holding forward with Swing behind when moving on runs a straight line, and so do auto-run and /follow over ground that slopes to one side (issue 95, reported by AssortedGoods, who found the loop in the source). The game lays every step along the ground by crossing the way you're going with the ground's normal twice, which turns it a little sideways on such ground, 2 degrees on a 15 degree slope crossed diagonally. That's the game's own, with or without VanaCore, and it carried auto-run off its line. The swing made more of it: it turned the camera toward the way the character went, the game then walked the character by the camera's new angle, and the run curved round. The step now keeps the way asked for and takes only its climb from the ground, its length as before; ground steeper than a normal of 0.3 up is left to the game. The swing goes by the way the game's walk was asked for, not the one the character went, so a wall it slides along doesn't turn the camera either, and leaves the camera alone within 5 degrees of straight ahead, so a stick held slightly off doesn't curve the run. Where the game's code isn't found, each says so in the log and works as it did (src\core\walkline.cpp, src\core\walkline.hpp, src\core\camera_behind.h, src\core\camera.cpp, src\core\overlay.cpp, src\core\VanaCore.Core.vcxproj, docs\reference.md, docs\ffximain-offsets.md, vanacore.example.ini, CONTRIBUTORS.md)

## 0.9.68

### New
- VanaCore App: each start shows one of six background pictures at random, where it always showed the same one. The pictures are assets\appthemes, made into 1280x720 JPEGs under app\res\themes by app\res\make_themes.py, which also writes app\res\themes.rc, built into VanaCoreApp.dll as BACKDROP1 to BACKDROP6; the App counts them and picks one as it loads its images. A picture added to assets\appthemes is in after running the script and rebuilding. res\background.jpg, the first of them, is gone (app\shared\ui.cpp, app\shared\ui.h, app\dll\VanaCoreApp.Dll.rc, app\dll\VanaCoreApp.Dll.vcxproj, app\res\make_themes.py, app\res\themes.rc, app\res\themes, app\README.md, installer\vanacore.iss, assets\appthemes)
- Nameplate icon and star settings only reach what they're for: the pearl's size and place (nameplates.pearl.*, and .bazaar.* from there) apply to the linkshell pearl, the bazaar bag and a staff GM picture, so a new adventurer's ?, a mentor's icon and the game's own GM icon keep the game's size and place, where every icon before a name was shrunk to 0.45 and moved with the pearl. With nameplates=stretched and the game's letters, the pearl, bag and star settings default to the game's (no moves, 1x sizes, 100% star spacing) and apply only when set, so stretched names keep the game's icons and stars, which were 0.45 and 0.65 of their size, the stars 40% of the game's distance apart and 20 pixels lower; the /vana sliders show those defaults. While xihdui is loaded (with Disable True Font while xihdui is loaded on), the names are left as the game draws them, as stretched with every plate setting the game's and no centring, so xihdui can lay out a name with its icon, where players copied 12 nameplates lines into their settings for it. Reported and measured by petreman in issue 85 (src\core\nameplates.cpp, src\core\graphics_names.h, src\core\gmicons.cpp, src\core\gmicons.hpp, addons\vanacore\vana\data.lua, addons\vanacore\vana\addons.lua, docs\reference.md, vanacore.example.ini, CONTRIBUTORS.md)

### Changed
- VanaCore App 0.1.22
- The Debug window's Collision view has a Camera Collision checkbox, which leaves out the walls that stop you but not the camera, and shows a docked ferry's or airship's collision in turquoise, as it's in the zone with no ship in too. A wall of a collision mesh with flags is one the camera goes through, so it's marked as the zone's collision is read, and what stops the camera is laid out first and drawn alone with the box ticked. Like the view itself ([graphics] collision.show), collision.camera is never saved (addons\vanacore\vana\debug.lua, src\core\graphics.cpp, src\core\ini.cpp, src\core\ini.hpp, src\core\zonefloor.cpp, src\core\zonefloor.hpp, src\gfx\floors.c, src\gfx\floors.h, src\gfx\vanacore_gfx.h, docs\reference.md)
- Aht Urhgan Whitegate's sea is there from the jetty at once, where the game's bare sea floor showed until the camera had turned far enough. The sea's level was taken only once several chunks of the zone's water had been drawn, and each counts once, as it's first drawn; the jetty looks out on one. In Whitegate alone, one chunk at the very level of the collision's water floors at the zone's rim is now enough (src\gfx\d3d8_water_level.h)
- Other programs can tell when the game is up and when it has ended: VanaCore.exe --pid-file <file> writes the game's process ID there once its process has started, and the event set when the game is up, Local\VanaCore.GameStarted.<pid>, is documented to stay as it is. The file goes as VanaCore.exe starts, so one left from an earlier start is never read, and it's renamed into place so it's never read half written (src\launcher\main.cpp, src\shared\vanacore\boot_info.hpp, docs\reference.md)
- Retail can start without the administrator prompt: [client] retail.admin=0, or Run as administrator off in the VanaCore App's Settings, starts PlayOnline with VanaCore.exe's own rights, through Windows' RunAsInvoker compatibility layer, as Windower does. The default stays as it was, as PlayOnline's own program asks for administrator rights. Asked for in issue 89 (src\launcher\inject.cpp, src\launcher\inject.hpp, src\launcher\settings.cpp, src\launcher\settings.hpp, src\launcher\main.cpp, app\dll\home_settings.cpp, docs\reference.md, docs\retail-signatures.md)
- Steam's overlay (Shift+Tab) works in retail started through Steam, and Steam counts the time FINAL FANTASY XI runs. Steam puts its overlay in the program it starts and counts while that runs, which was VanaCore.exe and not the game. As the game makes its Direct3D, before its device, VanaCore now loads Steam's own GameOverlayRenderer.dll in the game and connects to Steam through its steamclient.dll, both from Steam's folder; Steam's ids are handed on to the administrator start, which Windows gives no environment. On by itself when Steam started VanaCore; [client] retail.steam=1 is always, 0 never. Anything missing is a line in the log and the game carries on. Asked for in issue 90 (src\core\steam.cpp, src\core\steam.hpp, src\core\overlay.cpp, src\core\VanaCore.Core.vcxproj, src\launcher\steam_env.hpp, src\launcher\main.cpp, src\launcher\VanaCore.Launcher.vcxproj, vanacore.example.ini, docs\reference.md)
- VanaCore's water is off in Al Zahbi, which keeps the game's own (addons\vanacore\vana\data\water_zones.json)
- An addon preset's number sits in the middle of its circle: it was centred by its text box, which is wider than a 1 and has room over its digits, and is now centred by the digits as drawn (addons\vanacore\vana\addonpresets.lua)
- Addon presets: named sets of addons loaded together, on a Presets page under /vana > Addons. Each preset has a name, a switch, a condition and its addons. With no condition it loads its addons while it's on; with one it loads them in the zones, battlefields or on the main jobs named and unloads them after. Omen, Dynamis, Ambuscade, Nyzul Isle, Sortie and the like are known by their zones, and Any Battlefield by the Battlefield status the server gives. A preset unloads only what it loaded, so an addon from boot.txt or loaded by hand stays, as does one another preset still wants, and boot.txt is never written to. Names are typed with suggestions and become pills at a comma, a space, Enter or a click, amber when there's nothing of that name. /addons preset <number or name> [on|off] switches one from chat, a macro or a script; /addons preset alone opens the page. Presets are kept in config\vanacore\addon_presets.txt, shared by every character. Asked for in issue 87 (addons\vanacore\vana\addonpresets.lua, addons\vanacore\vana\addons.lua, addons\vanacore\vana\vana.lua, src\core\cmdhelp.cpp, docs\reference.md)
- Cutscene speed goes up to 10x, with 6x marked Recommended (/vana > Graphics > Display > Cutscene speed: Normal, 2x to 6x, 8x and 10x). TrueFPS stops at 6; at 10 a cutscene move's step is 20 ticks, the longest a long frame gives the game on its own, so the cap is 10 (src/core/framerate.cpp, src/core/smoothfps.hpp, addons/vanacore/vana/data.lua, docs/reference.md, vanacore.example.ini)
- Tab moves to the next text box on a /vana page (Shift+Tab back), in the order they're drawn: a Custom Buttons row goes from its name to its command, then to the next row's name. The window keeps ImGui's own tabbing off, Tab being the game's, so the boxes are noted as they're drawn and the one tabbed to is focused on the next frame (addons\vanacore\vana\vana.lua)
- /unalias <trigger> takes an alias off, as Windower's console command does, where it was an unknown command: Sage runs it for its aliases as it unloads, which printed "Unknown command //unalias" twice in the chat log (src\core\aliases.cpp, src\core\aliases.hpp, src\core\cmdhelp.cpp, src\core\commands.cpp, docs\reference.md)
- The arrow between a Custom Buttons row's name and command boxes (/vana > Game Options > Menus) sits centred in the gap between them, where it was drawn from the gap's middle and leaned on the command box: text_mid places text by its left edge, so the arrow is now moved back by half its width (addons\vanacore\vana\vana.lua)
- The main menu and the Action Menu take buttons of the player's own, each running a command as if typed (/vanasort, /vanamaps, an addon's command, a game command): /vana > Game Options > Menus > Custom Buttons, a name and a command a row with a bin to remove it, or [client] mainmenu.add and action.add ("Name=/command|Name=/command"). Addons add theirs with vana.gameui.add('main_menu' or 'action_menu', label, fn[, colour]). They look and are chosen like the game's own, the help line names the command, and the menu closes as it runs; each menu takes 8, the player's first. The main menu's go on page 1, which grows for them, or after page 2's items when it's one list, and vana.sort.menu can place them ('addon:<name>', 'button:<label>'); the Action Menu grows upward. A name is letters, digits and spaces, as many as fit on the button (11 to 14 by the letters, vana.gameui.label_fits), and the name boxes stop taking letters once it's full. None of the game's code is changed: the menus' layouts are rebuilt with the buttons and registered in place of the game's while the menu is shut (src\core\menubuttons.cpp, src\core\menubuttons.hpp, src\core\singlemenu.cpp, src\core\singlemenu.hpp, src\core\sortorder.hpp, src\core\lua_sort.cpp, src\core\gameui.cpp, src\core\gameui.hpp, src\core\lua_gamewin.cpp, src\core\lua_gamewin.hpp, src\core\lua_api.cpp, src\core\lua\vana.lua, src\core\configmenu.hpp, src\core\gamesettings.cpp, src\core\overlay.cpp, src\core\dllmain.cpp, src\core\VanaCore.Core.vcxproj, addons\vanacore\vana\data.lua, addons\vanacore\vana\vana.lua, docs\reference.md, docs\addons\07-game-interface.md, docs\addons\19-sorting.md)
- The /vana window's outer border and the lines dividing it (under the tabs across the top, beside the list of pages, the Time of Day bar's edges, and the line above the strip shown when the list is hidden) are black, a hard edge against the game, where they were a light grey-blue that stood out around the dark window (addons\vanacore\vana\vana.lua)

### Fixed
- The camera is no longer pulled in by a ferry or airship that isn't there. At the docks (Aht Urhgan Whitegate, Nashmau, Selbina, Mhaura, Bibiki Bay, the airship ports and Kazham) the zone holds the ship's collision all the time, though the ship is drawn only while it's in, so the camera ran into an unseen ship: at the foot of Whitegate's ramp it was pulled in to the character. While the camera looks for what's in its way, the pieces of a ship that isn't in are given the sub-area that's loaded, which the game's own checks leave out, and put back after, so what you can walk on is unchanged. With the ship in, it stops the camera as before. Which ships are in is read from the zone's ship entities four times a second. The game's camera update is VanaCore's to call in these zones whatever [camera] view.fresh is (src\core\camera_ships.h, src\core\camera.cpp, src\core\camera_view.h, src\core\camera_walls.h, src\core\game.cpp, src\core\game.hpp, src\core\zonefloor.cpp, src\core\zonefloor.hpp, src\core\VanaCore.Core.vcxproj, docs\reference.md, docs\ffximain-offsets.md)
- True Sky's clouds differ from zone to zone, come in three layers and nearly clear in sunshine. Cloud amount, speed, size, height and streaks are sliders with two pins, a lowest and a highest, and every zone you enter picks its own value between them, kept till the next (a Mog House keeps its city's). Either number can be clicked to type it, and a size past the slider's 2 goes up to 4. Parallaxing clouds, on, draws low, middle and high clouds in place of the one layer, each moving slower than the one under it, the high ones hardly at all: the ray march runs once per layer, and in overcast weather the low one still covers the sky itself. Sunny weather has a tenth or so of the sky in clouds where it had about half: however low the cover went, the noise's line left half the sky speckled, so it's now cut further down under a cover of 0.1, and sunshine's own cover is lower. Other weathers look as they did, heat waves and hot spells thinning too at a low cloud amount. The one value each slider had before, under the key alone, is no longer read: presets and resets had written it whether or not it was ever picked (src\gfx\sky.c, src\gfx\sky.h, src\gfx\gfx.h, src\gfx\gfx_d3d12_sky.h, src\gfx\vanacore_gfx.h, src\gfx\native\native.c, src\core\graphics_sky.h, addons\vanacore\vana\data.lua, addons\vanacore\vana\draw.lua, addons\vanacore\vana\vana.lua, docs\reference.md, vanacore.example.ini)
- Starting the game no longer flashes a console window: VanaCore.exe is a windowed program, as Windows gives a console program its window before any of its code runs, and it makes its console only when there's something in it for the player: a question such as a one-time password, an error to read, the game's log, or a bootloader's lines. What it said before is then on it. /vana > Client > Developer > Show the console window ([client] attached=1) has it from the start, as before. A program that gives VanaCore.exe its output still gets it there. Asked for in issue 91 (src\launcher\prompt.cpp, src\launcher\prompt.hpp, src\launcher\report.cpp, src\launcher\report.hpp, src\launcher\main.cpp, src\launcher\VanaCore.Launcher.vcxproj, addons\vanacore\vana\data.lua, docs\reference.md)
- Keys that Ashita addons bind by Ashita's own names (NUMPAD+, PAGEUP, ESC, PRTSCR) work: the key names an addon asks for were looked up in Windows' list, which calls them "Num +" and "Page Up", so the addon got no key and its bind was never made. The names are now Ashita's own table, both ways (name to key and key to name), and /bind takes them too, where a name isn't one of its own. A name only Windows has is still taken. Reported in issue 86 (src\core\binds.cpp, src\core\binds.hpp, src\core\binds_ashita_keys.h, src\core\compat\ashita\core.cpp, src\core\VanaCore.Core.vcxproj, docs\reference.md)
- Presets have a tab of their own in /vana, after Mods, and there's one list of them: the Graphics presets and the HUD Manager's are together, and saving one has a checkbox for each thing to put in it: GFX, Game Options and HUD Layout. Loading a preset sets only what it holds, and each one shows what that is, in green where your settings are from it. The newest saved is at the top. Import is a page of the tab in place of a window over it, and Low, Medium, High, Max and Vanilla UI are under the saved ones. The two lists were files of their own, read once and written whole, so with two games open one could write over a preset the other had just saved: they're now in config\vanacore\presets.ini, read again before every write. The old vanacore.presets.ini and vanacore.hudpresets.ini are taken in the first time and left as they were, a HUD preset with a Graphics one's name getting " HUD" after it. Auto save goes on saving HUD Layout and Game Options changes into the preset they were loaded from, and only what changed; GFX changes with Update. An exported preset says what it holds, and older ones are read by their settings. /vana preset <name> loads all a preset holds, /vana hudpreset <name> and the HUD Manager's drop-down its Game Options and HUD Layout, and the HUD Manager's pen opens the tab. The top tabs have a little less room at their sides and between icon and name (addons\vanacore\vana\vana.lua, addons\vanacore\vana\hud.lua, addons\vanacore\vana\share.lua, addons\vanacore\vana\data.lua, docs\reference.md)
- Logging in is about a second faster: the black screen after the character select no longer waits out the game's fade. Once a character is picked the game fades the screen to black, and logs in to the map server only when it finds the screen at full colour, which it looks at once every 60 frames; the fade made it miss the first look and wait for another. That fade is now left out, so the first look finds it: 1.0 second in the wait, and 2.8 seconds from the lobby's answer to the first map packet where it was 3.8. The game's 60-frame count stays. Starting it at 0 left the world black on CatsEyeXI, as the fade's black end was written after the wait and the game's fade back in is skipped at login. Only fades in the first 3 seconds after the character select are left out: cutscenes, zoning and logging out fade as before. No game code is patched; the game's live fade is found by its code, the same in CatsEyeXI's client and retail's. The wait was found and measured by petreman in issue 93 (src\core\loginfade.cpp, src\core\loginfade.hpp, src\core\overlay.cpp, src\core\VanaCore.Core.vcxproj, docs\reference.md, docs\ffximain-offsets.md, CONTRIBUTORS.md)
- Nashmau's water no longer clips and flickers in squares as the camera turns. Under its blended sea sheets the harbour has a solid sea floor of flat 80- and 40-yalm squares (water_m), each drawn by the camera's distance, at the very height VanaCore's sea plane took as the sea's level, so the two took the depth test in turn. A flat sheet of the ground at the sea's level is now dropped while VanaCore's sea plane is drawn (with collision water under it, flat as a sea chunk is; without, level and within 0.1 yalm of the sea), its own baked water with it, and the game's level water sheets at the sea's level are dropped before the ripple check, where Nashmau's, scaled and turned by an effect, were kept as the game's. VanaCore's water is off in The Boyahda Tree (addons/vanacore/vana/data/water_zones.json, src/gfx/d3d8_water.h)
- Retail should no longer crash as the game closes: PlayOnline goes on reading the controller for a second or so after FFXiMain.dll unloads, until pol.exe ends with it, and VanaCore read the game's gamepad "works while inactive" switch at its address in the unloaded DLL. The switch is now held to only while the FFXiMain.dll it was found in is loaded: with it gone there's no switch, as before the game loads, and a game loaded again is looked in again. The switch's read is guarded too, for an unload between that check and the read. Reported in issue 88 (src\core\input_background.hpp)
- The game's XInput check (a WMI query over every PnP device, about 250 ms on the game's thread) is answered from VanaCore's cache in retail again, where a game whose saved pad isn't plugged in asked WMI about 20 times a minute. The check is looked for once, at the first controller search, and in retail that's PlayOnline's own, made before FFXiMain.dll loads, so it was never found. It's now looked for at the game's own first search, one whose callback is in FFXiMain.dll, and a search from outside the game is logged as one. The XInput check moves out of input.cpp into an include unit of its own. Reported in issue 94 (src\core\input.cpp, src\core\input_xinput.hpp, src\core\VanaCore.Core.vcxproj)
- Nashmau's harbour water is seen into only a yalm deep, so its bed's few flat steps, which the game's own water hid, no longer show through VanaCore's water as hard-edged patches. data\water_zones.json can now give a zone's water a depth of its own ("depth", 0.5 to 20 yalms, in place of [graphics] water.depth there), read with the zones whose water is off and handed to the renderer with them (addons\vanacore\vana\data\water_zones.json, src\core\water.cpp, src\core\water.hpp, src\gfx\d3d8.h, src\gfx\d3d8_water.h, src\gfx\d3d8_water_level.h, src\gfx\d3d8_water_light.h, src\gfx\native\native.c, src\gfx\vanacore_gfx.h, docs\reference.md)
- True Sky keeps the game's stars with Game's clouds off, dimmed by VanaCore's clouds in front of them as the sun and moon are. The game's stars are a dish round the camera the same shape as its cloud layers ("star" and "stardust", 232 and 240 across to the clouds' 240), so sky_hides left them out with the clouds. They're added to the sky (their effects' blend 0x48, Src_One_Add) where the cloud layers are laid over it (0x44), so an added dish is now kept, unless a cloud layer was drawn with its texture (a layer's glow, its model drawn again added), and sky_object takes it as it takes the moon while the game's clouds are left out (src\gfx\sky.c, src\gfx\sky.h, src\gfx\d3d8.c, docs\reference.md)
- VanaCore's water should show in Bibiki Bay again: its sea is effect meshes (type 0x1F, named umi1), not map models under a water directory, so VanaCore never knew it as water. The game's effect mesh loading is now hooked as well as its map model loading, and a mesh named for water or kept under a water directory is water. The game gives these meshes vertex buffers back from its pool of released ones, so a buffer written while a model loads now takes that model's water flag, set or cleared, where before only buffers made then were flagged and a reused one kept another model's. Setting the loading flag no longer waits on the graphics thread, the flag being the calling thread's own. The water sheet check's floors start empty, so its log no longer reads what the stack held. Bastok Mines (234) is on the no-water list (src/core/water.cpp, src/core/water.hpp, src/gfx/d3d8.c, src/gfx/d3d8.h, src/gfx/d3d8_fe.h, src/gfx/d3d8_water.h, src/gfx/native/native.c, src/gfx/vanacore_gfx.h, addons/vanacore/vana/data/water_zones.json)
- Equipment Stats on retail counts ordinary augments as the item's help shows them: Chironic Hose with Mag. Acc. +31 and "Mag. Atk. Bns." +29 adds those, not +63 and +61, a cape's spell interruption rate down 10% adds 10%, not 6%, and an Ambuscade cape's fifth augment is counted. Ordinary augments were worked out from the CatsEyeXI server's augment table, which on retail gave other numbers than the game: paired Mag. Acc. and "Mag. Atk. Bns." (augment 70) n + 33 for n + 1; DEF, Evasion, Mag. Evasion, Save TP, spell interruption rate down and status resistance (1152 to 1158, 360) n + 10, n + 3 or n + 2 for (n + 1) x 10, x 3 or x 2; the attribute augments' lowered stats (526 to 549) n + 1 for half that; an element pair (785) and the "Resist" augments (182 to 188) on other stats; augment 45 adding death resistance; and the words at +2 to +8 only, where an item without flag 0x40 has a fifth at +10. On retail each augment is now read by the game's own item help code (found by its code; FFXiMain.dll 0x100FED40 in the 2026 client), called for one word at a time, and its lines are counted by the augment texts' stats, which grow by about 100 (elements, resistances, skills, recasts, magic and breath damage taken...; ranked gear's lines use them too). An augment with a line VanaCore has no stat for (a "Pet:" and its lines, a weapon skill's name, "Waltz" TP cost) is counted from the table as before, and so is every one if the help isn't found or a call to it faults (the log says so). CatsEyeXI is unchanged: its server applies its table's numbers. Checked offline by running the game's help code on every augment id: its numbers match Windower's augment table wherever that has the id. /vana statsdump says each help line. Reported by Tyverion in issue 74 (src\core\equipaug.cpp, src\core\equipaug.hpp, src\core\equipstats.cpp, src\core\equipstats_augments.h, src\core\equipstats_dump.h, src\core\equipstats_lua.h, src\core\test\equipaug_test.cpp, docs\reference.md, docs\addons\04-game-data.md)
- Cutscenes can play faster again: Cutscene speed (/vana > Graphics > Display, [client] cutscene.speed) plays them 2 to 6 times faster at the frame rate they already have, as TrueFPS's cutscene speed-up does, and holds at normal speed while the cutscene asks a question or for an item (its query, evitem, evitem01 and comyn menus). Normal, the default, changes nothing. Since smooth timing, Cutscene FPS at Unlocked kept the game at its normal speed, so cutscenes no longer played faster, while its tip and the FastCS notice still said they did; VanaCore's port of TrueFPS's engine had left the speed-up out. In an event with the speed above 1 the event now runs on smooth timing at any rate, and the speed applies while the client's own event flag is up too. The Unlocked tip and the FastCS notice now point to Cutscene speed, and fps.cutscene, cutscene.speed and vsync.cutscene are documented. Reported by Mr-Sithel in issue 84 (src/core/framerate.cpp, src/core/smoothfps.cpp, src/core/smoothfps.hpp, addons/vanacore/vana/data.lua, addons/vanacore/vana/vana.lua, docs/reference.md, vanacore.example.ini, CONTRIBUTORS.md)
- The main menu has an Addons button under Config that opens VanaStore (/store), while VanaStore is loaded and [client] mainmenu.addons is on (the default; VanaStore's Settings switch): on page 2, which grows a row for it, or under Config in the one list, and after the game's buttons when an addon's order hides Config. Page 2's layout is rebuilt with it and registered in place of the game's while the menu is shut, and its handler gets a copy of its table of functions whose input runs it; a page 2 VanaCore doesn't know is left as it is, and the log says so (src\core\singlemenu.cpp, src\core\singlemenu.hpp, docs\reference.md)
- The game's Config list (Main Menu > Config) has VanaCore and HUD after its own items, no longer FPS Graph and Game Stats (still /vana graph and /vana stats), so three addons' buttons fit there where one did (src\core\configmenu.cpp, vanacore.example.ini, docs\addons\07-game-interface.md, docs\addons\examples\add_button.md)
- Custom Action Menu buttons show on every target, straight after the commands the game shows there (Chat, Magic, Abilities, Trust, Items, Trade and Check on yourself), up to 13 rows in all, where they weren't shown. The Action Menu's commands can also be put in an addon's order and some hidden: vana.sort.action(order, {hide = ...}) and vana.sort.action_items(), which VanaSort's new Action Menu page uses, with the player's and addons' buttons placed among them ('button:<label>', 'addon:<name>'). The order applies to whichever commands the target has, and a target whose every command is hidden keeps the game's list. vana.sort.menu_items() also gives the buttons added to the main menu now, so a sorting window can place them. The game's Action Menu code asks VanaCore at four places, found by their code so another client's are left alone: the list once it's made (ours added and the order applied), a row's label, the help line, and the frame for the count, with frames for 11 to 13 rows made as the game's (src\core\menubuttons.cpp, src\core\menubuttons.hpp, src\core\sortorder.cpp, src\core\sortorder.hpp, src\core\lua_sort.cpp, src\core\singlemenu.cpp, src\core\gameui.cpp, src\core\gameui.hpp, docs\reference.md, docs\addons\07-game-interface.md, docs\addons\15-api-reference.md, docs\addons\19-sorting.md, addons\vanacore\apiexplorer\reference.lua)
- VanaStore can install Ashita and Windower addons: VanaCore installs them into addons\ashita\<name> and addons\windower\<name>, including zips exactly as their authors published them (often GitHub's zip of the repository, with the files in a folder such as CatsEyeXI-Conquest-main or at the zip's top), and "Load at every start" adds /addon load <name> ashita or windower. package_info and package_install take a second argument from the store, { framework, name, root, sha256 }: a plain zip's files under root become <name>\, which must hold <name>.lua, a repository's own .git*, .github, .vscode and .idea are left out, every existing check still applies, and a file whose SHA-256 isn't the site's is refused. Ashita's libs and customcolors and Windower's libs and res are never replaced, and an update keeps the old folder in backups\addons\ashita or backups\addons\windower. vana.addons.package_frameworks and package_sha256 tell the store what this VanaCore takes; until now the store sent these addons to their page on the site (src\core\addonpkg.cpp, addonpkg.hpp, addonpkg_lua.cpp, docs\reference.md, docs\addons\15-api-reference.md, addons\vanacore\apiexplorer\reference.lua)
- Windower addons get 'job change' only when the main or sub job changes, as in Windower, not at every level up, level sync or capped area. Addons that reload on it no longer do so at each level: Sage asked Sage Desktop for the job's default profile again, replacing the profile picked there, and GearSwap reloaded the job's file. A level changing on the same jobs is 'level up' or 'level down', as before (src\core\lua\compat\windower.lua, docs\reference.md)
- Water Shader has a Water Style: Custom (the default) is VanaCore's own water, unchanged; Game keeps the game's own water and mirrors the world and the sky in it on every deep-water surface the zone's collision has, ray traced through the zone with Reflections' Method at Ray Tracing and from the screen otherwise, without floor reflections on. World mirror sets its strength, Mirror reach how far it reaches and Mirror ripple how much the water's own ripples break it up; the rows that only change VanaCore's water are locked at Game, and Portfix's water fix stays on there since the game draws the water. It needs DirectX 12 (DirectX 11 shows the game's water as it is) and shallow water isn't mirrored (src\gfx\gfx_d3d12_water_hlsl.h, src\gfx\gfx_d3d12.c, src\gfx\gfx_d3d12_floors.h, src\gfx\gfx_d3d12_rt.h, src\gfx\gfx_d3d12_rt_hlsl.h, src\gfx\gfx_d3d12_rtfx.h, src\gfx\gfx_d3d12_wet_hlsl.h, src\gfx\gfx_d3d12_cmask.h, src\gfx\gfx_d3d12_copies.h, src\gfx\gfx_d3d11.c, src\gfx\gfx_shared.c, src\gfx\gfx_shared.h, src\gfx\d3d8.h, src\gfx\d3d8_water.h, src\gfx\d3d8_water_level.h, src\gfx\native\native.c, src\gfx\vanacore_gfx.h, src\gfx\VanaCore.Gfx.vcxproj, src\core\graphics_water.h, src\core\portfix.cpp, addons\vanacore\vana\data.lua, docs\reference.md)
- The VanaCore label that slides in as the game starts is now "VANACORE" in capitals, a little spaced, in Segoe UI Bold, in a brighter blue running from cyan (#78F0FF) to azure (#2896FF) left to right; the version stays light yellow. Segoe UI is Windows' own, so the font is no longer carried in VanaCore.Core.dll; where Windows hasn't it (Wine) the label is in Tahoma, and the log says so (src\core\overlay_label.h, src\core\overlay.cpp, src\core\VanaCore.Core.rc, docs\reference.md, THIRD_PARTY_NOTICES.md)
- Releasing a summon no longer turns the ground behind it grainy while it fades: the softness of the shadows, occlusion and depth of field on sand or grass seen through a fading summon stays as it was. A see-through body (a summon fading out after Release or in as it arrives, Invisible, a character faded near the camera) was drawn into the world's depth as if it were solid, since the depth of every glowing body is now taken so True Sky doesn't show through it; the effects then worked out the ground behind it at the body's distance, and the temporal pass, which keeps no history for what moves, showed their raw grain until the fade ended. The game lays each such body over the scene with one quad whose alpha is the body's own, 0x80 when it's solid, so each body's quad is noted and its depth is taken the next frame only if it was solid; glow_depth moved to an include unit of its own (src\gfx\d3d8_glow_depth.h, src\gfx\d3d8.c, src\gfx\VanaCore.Gfx.vcxproj)

## 0.9.67

### New
- VanaCore App: Unbound XI is in Add a server's directory, with its own icon, and signs in on its website from there. The directory is now a file built into the App, res\server_directory.json, instead of a list in the code: each server's name, login host, XI Loader version, link, icon and whether its launcher installs its own client, and for a server that signs in on its website, that site and its Sign In button's label. A server added From an install with a listed host takes its website sign-in from its listing too, and the Sign In button and its hint say the listing's label. app\README.md says how a server adds itself to the directory with a pull request (app\dll\directory.cpp, app\dll\directory.h, app\dll\home_servers.cpp, app\dll\home_pages.cpp, app\dll\home.h, app\dll\VanaCoreApp.Dll.rc, app\dll\VanaCoreApp.Dll.vcxproj, app\res\server_directory.json, app\res\server_unboundxi.png, app\README.md, docs\reference.md)

### Changed
- VanaCore App 0.1.21
- Windower addons: a loader for Lua 5.1 precompiled chunks, the first half of running addons that ship their files compiled (Sage ships all of them, and fails with "cannot load incompatible bytecode"). Windower's Lua is PUC Lua 5.1, which runs luac's chunks; VanaCore's LuaJIT takes only its own bytecode, so each 5.1 function is made into Lua source doing the same, instruction for instruction (registers as locals, jumps as gotos, captured registers as one-slot tables closed as 5.1 closes its upvalues), with Windower's own opcode numbering. Not hooked into the addon's main file, require, loadfile, dofile, load or loadstring yet, and not built into VanaCore.Core.dll. tools\luatest\lua51_test.lua checks it against Windower's own Lua (plugins\LuaCore.dll, through lua51ref.c) (src\core\lua\compat\lua51.lua, tools\luatest\lua51_test.lua, tools\luatest\lua51ref.c)

### Fixed
- Windower addons that ship their files precompiled now load: Sage (its main file and all 42 of its lib files are Lua 5.1 chunks) no longer fails with "cannot load incompatible bytecode". Windower's Lua runs a chunk its string.dump made as it runs source, and LuaJIT takes only its own bytecode, so compat\lua51.lua's loader, which makes each 5.1 function into Lua that does the same, is now used wherever a Windower addon loads one: its main file, require's file searcher, loadfile, dofile, load (a reader's error is load's nil and message, as in 5.1) and loadstring. It's built into VanaCore.Core.dll and loaded the first time a chunk comes. Tables are made with 5.1's sizes (NEWTABLE's, and SETLIST growing the array part) so # finds 5.1's border. tools\luatest\run.cmd, with VANACORE_WINDOWER set, runs lua51_test.lua's program under Windower's own Lua from source and under VanaCore from the chunk, plain and stripped, and the outputs must match (src\core\lua\compat\lua51.lua, src\core\lua\compat\windower.lua, src\core\addons.cpp, src\core\resource.hpp, src\core\VanaCore.Core.rc, src\core\VanaCore.Core.vcxproj, tools\luatest\lua51_test.lua, tools\luatest\lua51ref.c, tools\luatest\run.cmd, docs\windower-api.md, docs\reference.md)
- VanaCore App: servers whose own launcher signs in on their website (Unbound XI's Discord sign-in) can be played from the App. A server added From an install of such a launcher keeps its website (launcher.config.json's siteOrigin for its loginHost, signin= in server.ini) and has no names or passwords: Sign in with Discord (the Accounts tab, the Overview, or START before signing in) opens the website's sign-in in the browser, and the session it gives is kept as the account, sealed for this Windows user. Each START asks the website for a single-use game login and starts VanaCore.exe with it in an xiloader --json file in TEMP, deleted once read; VanaCore.exe sends the login_token in place of the password, never retries it, and says to start again from the App when the server answers that it ran out or was used. From Ashita and From Windower on such a server use the Ashita or Windower its own install came with, without asking for a folder, and can start the server's boot script over with that install's lines (the old one kept as <boot>.before-migrate) or add them to it; a new server from such an install starts with an empty boot script rather than Retail's (app\dll\signin.cpp, app\dll\signin.h, app\dll\home.cpp, app\dll\home.h, app\dll\home_servers.cpp, app\dll\home_pages.cpp, app\dll\home_addons.cpp, app\dll\VanaCoreApp.Dll.vcxproj, app\shared\ui.cpp, app\shared\ui.h, app\README.md, src\launcher\login.cpp, src\launcher\login.hpp, src\launcher\account.cpp, src\launcher\account.hpp, src\launcher\main.cpp, src\launcher\settings.hpp, docs\reference.md)
- Private servers whose install has no patch.ver (Unbound XI's) no longer close a second after FFXI starts. The game's start reads that version file and checks it against PlayOnline's; with none, it quits. Where the client's folder has no patch.ver, VanaCore skips that read as the game does for a build without one, as Ashita's Sandbox starts it, and says so in the log; FxFileManager's version text is then empty, which everything reading it already allows for (src\core\game_files.cpp)
- Windower addons and plugins: a command typed with one slash (/dp gun) reaches the addon or plugin whenever the game has no command of that name, while a name the game has stays the game's, as in Windower: the Assist addon's command is //assist and /assist targets as the game does, Parse's is //p and /p stays party chat. VanaCore now reads the game's own list of its 277 slash commands from FFXiMain.dll (found by its /assist record; if it isn't found, every /name stays the game's), exposed to addons as vana.chat.game_command(name). The App's From Windower import writes an addon's or plugin's command with // as Windower's scripts mean it, so a boot script's "assist me" no longer runs the game's /assist (src\core\commands.cpp, src\core\commands.hpp, src\core\compat\windower\host.cpp, src\core\lua\compat\windower.lua, src\core\lua_api.cpp, app\dll\migrate.cpp, app\README.md, docs\reference.md, docs\ffximain-offsets.md, docs\addons\05-chat-and-commands.md, docs\addons\13-ashita-and-windower.md, docs\addons\15-api-reference.md)
- The VanaCore label that slides in as the game starts is restyled: "VanaCore" in PT Serif Bold, the VanaCore App's font, in a blue running light to deep, then its version in light yellow, and no longer "- CatsEyeXI" after it, as it shows on every server and retail. The font is carried in VanaCore.Core.dll and loaded for the game alone (Georgia if it can't be); font.size, font.outline and font.background still size, edge and box the label, and font.family, font.bold, font.italic and font.color are now the FPS counter's alone (src\core\overlay_label.h, src\core\overlay.cpp, src\core\overlay.hpp, src\core\dllmain.cpp, src\core\VanaCore.Core.rc, src\core\VanaCore.Core.vcxproj, addons\vanacore\vana\data.lua, vanacore.example.ini, docs\reference.md, THIRD_PARTY_NOTICES.md)
- Chat log: with a line spacing set, the last pixels of a row no longer show at the top of the log while lines are held over it. The hold window's layout each frame sized it again at 16 pixels a row, for its part and for the window laid on the log, so the log kept its own spacing for a held row and drew the extra row a new line slides out of under the hold window, its bottom edge left showing. Both of those sizes now take the spacing too, all seven sites or none (src\core\chat_lineheight.h, docs\ffximain-offsets.md)
- Zone lines: the dot at a doorway's side no longer glows on its own while the dots beside it fade, as the camera puts that side near the screen's edge. The fade toward a wall looks a few steps along the line for the scene just in front of it, and a step past the screen's edge was taken as open air: the end dot, every step of it off the screen, stayed fully lit while its neighbour's first step found the wall. A step past the edge is now looked at where the line leaves the screen, and a dot just off the screen is hidden or shown by the scene at the edge rather than always shown (src\gfx\gfx_d3d12.c)

### Misc
- README: the launcher picture shows UnboundXI with its own icon, in its window and in the Retail window's server list (assets\launcher_preview.png)
- README: the Retail & Private Servers section no longer says it's in active testing (README.md)
- README: the download section is now Retail & Private Servers, with the new VanaCore Launcher button and a picture of the launcher under it (a retail profile and a private server profile side by side); the same picture heads the VanaCore App's README (README.md, app\README.md, assets\download_retail.png, assets\launcher_preview.png)

## 0.9.66

### Changed
- Ashita addons: a style.FontSizeBase an addon sets (imguistyle's saved size) holds from the next frame on, wherever it's set. ImGui puts the drawing font's size back into the live style at every Begin, PushFont and PopFont, and VanaCore loads addons inside ImGui's frame, so the size imguistyle loaded at login was gone by the frame's end; it's now also ImGui's next-frame size, as ImGui's own style editor sets it. The default stays 18 px, Ashita 4.30's own (Ashita takes another only from its boot config's [ashita.imgui.fonts]); VanaCore's own windows follow the size as they follow ImGui's font size (issue #82) (src\core\lua_imgui_methods.inc, docs\reference.md)
- Windower addons: get_camera's x, y and z are where the camera is in the game's own axes, y the height, as Windower copies them from matrix_inverse's fourth row (LuaCore 0x10090232); they were in get_mob_by_*'s order, z the height. questmarks checks the two agree every frame and, while they didn't, drew no quest marks over anyone's head (issue #81) (src\core\lua\compat\windower.lua, docs\windower-api.md)

### Fixed
- Ashita addons that pack a negative number as a 4-byte unsigned integer work again: Captain no longer fills the chat log with "bad argument #2 to 'pack' (unsigned overflow)" on every packet. Ashita's string.pack, string.unpack and string.packsize are Lua 5.3's with a 32-bit Lua Integer (read from Ashita's Addons.dll): j, J, l, L and T are 4 bytes, a number is cut to 32 bits toward zero (out of range or NaN is -2^31), overflow is checked only under 4 bytes, bytes past 4 extend the sign for signed options and are 0 for unsigned, and unpack gives 32-bit signed results (I4 FF FF FF FF is -1). The compat had j at 8 bytes and refused I4 -1, which bit.bor's signed results give for any float with its sign bit set. A test of every format against Ashita's behaviour runs in tools\luatest (src\core\lua\compat\ashita.lua, tools\luatest\ashita_pack_test.lua, tools\luatest\run.cmd)

## 0.9.65

### Changed
- Any resolution can be typed in: /vana > Graphics > Display has a pencil before Resolution, Background resolution and UI resolution (issue #83)
- Buttons: the nudge and flash bytes are made writable in short runs (at most 512 bytes each, the window draw's and the button place's) in place of one stretch of about 4 KB round them all. With cpu.x87 on, a longer stretch of the game's code made writable takes every converted function back for half a second, and with the main menu's own buttons.selected.nudge or .flash these bytes are written at its draw and back after it, every frame: the copies stayed off while those windows were open, with a 10 to 35 ms frame each time they opened. A run this short gives back only the functions it touches. Nothing is written unless every run could be made writable, and the protection is put back last run first, so two runs on one page leave it as it was. Nothing else changes with cpu.x87=0 (src\core\buttons.cpp)
- The game's Direct3D 8 calls on a thread of their own (fethread, off by default) (#80)
- Macs: the game's x87 code runs as SSE2 (cpu.x87, off by default) (#79)

## 0.9.64

### Fixed
- gfxthread: FFXI's own loader thread, which makes about 17,000 Direct3D 8 calls in the game's first seconds (textures and buffers made, filled and let go of), no longer uses the back end while the drawing thread is using it too. Such a call now has the thread stand between two of its calls and is made meanwhile, so a start with gfxthread on is as safe as one without; one that lets go of something the queued draws may read (a texture or buffer destroyed, a buffer's memory written, a shader's tokens) or that draws first waits for everything queued before it, as it would have been made before it without the thread. The game's thread pays a thread id compare a call; the drawing thread looks at one number between its calls. FFXI keeps the loader apart from its own thread (none of the loader's calls came while the game's thread was inside one, in three starts), so nothing changes with gfxthread off (src\gfx\gfx_thread.c, gfx_thread_other.h, native\native.c, gfx.h)
- Lamp Lights: tall Mass Grass in front of a lamp-lit wall no longer looks see-through, with the wall's lit patches and their edges showing on the blades. The lamps' light was worked out on the world without the grass, so each blade took the light of the surface behind it, and short tufts only looked right because the ground was close behind them. A pixel the grass covers is now lit where its blade stands, facing every way, while the light's rays and shadows still pass through the world without the grass, so blades shade neither each other nor the ground. Direct3D 12 only (src\gfx\gfx_d3d12_lamp_hlsl.h, gfx_d3d12_lamp_layer.h, gfx_d3d12.c)
- Zone lines: dots, sparkles and line ends no longer blink on and off as the camera moves past an edge, a blade of grass or a walking character. Each depth test took a yes or no from the one texel a point fell in, which flipped frame to frame over a step in the depth; it now reads the four nearest texels and gives a share, over a dot's own size, and a mark partly behind the scene is dimmed by as much (src\gfx\gfx_d3d12.c)
- Summons and trusts with a glow are solid against True Sky and the other effects: Fenrir no longer looks see-through to the clouds behind him. The game draws such a character only into the glow's own full-size picture and lays that over the finished world as 2D quads, so the world's depth never had it, and every effect that reads the depth (god rays, depth of field, fog, the grass, water, rain and sand drawn at the scene's end) took its pixels for the sky or wall behind it. Each of its 3D draws is now drawn again into the world's depth, no colour, with the world's camera and DLSS's sub-pixel step; not when the picture is the world's own (a heat haze) (src\gfx\d3d8.c)

## 0.9.63

### New
- Reflections: Strength in /vana runs 1 to 25 in place of 1 to 10, for finer steps (0.08 a step, was 0.2); 25 is the old 10. vanacore.ini keeps the same strength (refl 0 to 2), so a saved one looks as it did and shows on the new scale (the old 6 as 15); the default is still refl 1.0, shown as 12.5, so turning the effect on, the row's reset and the panel's Reset all write the same (addons\vanacore\vana\data.lua, docs\reference.md)

### Changed
- Menus over addons: [client] menus.ontop.feather (Game Options > Menus > Fade addons near menus, 0-64 px, default 0): where a game window goes over an addon's window (vana.ui.game_on_top), the addon's window fades into it over that many pixels in from the window's edge instead of stopping at a straight line. The cut out of VanaCore's interface layer follows window.corners and window.corners.size where the menus have them (round or cut, with a pixel's fade at 0), drawn as a shaped ring and fill (ZERO, INVSRCALPHA) in place of the clear. VanaCore's Direct3D 12 or 11 only; plugins' drawing, in the game's picture, keeps the straight edge (src\gfx\d3d8.c, d3d8.h, native\native.c, vanacore_gfx.h, src\core\chat.cpp, addons\vanacore\vana\data.lua, vanacore.example.ini, docs\addons\06-drawing.md)
- Sand: no dust storm wall or storm haze in Valkurm Dunes. The wall stands on a ring round the zone's sand, which there runs to the shore, so it stood out over the sea, and the haze lay over the water; the dust and grit blowing past and the sand drifting along the ground stay (src\gfx\sand_air.h, docs\reference.md)
- /ambient help lists what /ambient takes in the chat log: on and off, a strength in percent, and the plain toggle a key bind can run. Before, any word it didn't take printed one line, and Ambient Light Strength's tooltip didn't name the command (addons\vanacore\vana\zonelight.lua, data.lua, docs\reference.md)

### Fixed
- Mods > Portfix: voetre's portfix (github.com/voetre/portfix, MIT), fixes for graphics the PC port draws wrong, ships with VanaCore as an Ashita plugin, plugins\mods\portfix.dll, built from VanaCore's fork vekien/vana-portfix (93709dd: no check for new releases on GitHub, its settings from VanaCore, the game's skinning call shared). [graphics] portfix (on by default) loads it at the first frame, before boot.txt's plugins, each fix its own switch in /vana > Mods > Portfix (portfix.water, halo, halomax, shine, buttons, disint, aura, depth, night, mouse; halomax and mouse off, VanaCore answering the window's frame itself), changed while the game runs through the plugin's portfix_set and portfix_halomax with nothing in the chat log. A fix VanaCore draws itself stands down: water with the Water Shader, halos with glow other than 256 (Direct3D 12 and 11), shine with Shiny gear (Direct3D 12). While it's loaded another portfix isn't (/load portfix says why). cpu.skin calls through portfix where portfix took the skinning call first, in place of doing nothing. Credited in THIRD_PARTY_NOTICES.md (its MIT licence, also beside the DLL and in licenses\), LICENSING.md and the README; proposed in issue #65 (src\core\portfix.cpp, portfix.hpp, skinbuf.cpp, overlay.cpp, graphics.cpp, graphics.hpp, plugins\mods\, build-release.bat, addons\vanacore\vana\data.lua, vana.lua, docs\reference.md, vanacore.example.ini)
- A stats recording no longer crashes the game on a Mac (issue #78)
- Graphics: [graphics.effects] gfxthread (off by default, Direct3D 12): the back end's work for a frame made on a thread of its own, a frame behind the game's, after issue 73's proposal. The game's calls go into a 16 MB ring and the thread makes them in order: a draw as the bytes that changed since the last one from the same place, static buffers read where they lie (a lock or a release of one waits for the queued draws that read it), the lights, the player's pool and the fog queued with the draws. The water's and Living Sand's scene copies, the water's mirror and the sky's small reads are answered from what the back end last gave and checked in the thread's turn. frames_ahead (1) says how many frames the game may get ahead. Lower Jeuno at a 1024x1024 scene: 93 to 116 fps; nothing where the graphics card is the limit. A sky copy the back end makes again (the scene another size) is let go 12 frames later, not at once: with the thread on, the water was drawn with the freed one and the graphics card hung. A buffer lock sends the character draws kept from it before it waits (src\gfx\gfx_thread.c, gfx_thread.h, gfx_thread_kept.h, gfx_dispatch.c, gfx_d3d12.c, gfx_d3d12_sky.h, gfx_d3d12_copies.h, gfx_d3d12_mirror.h, gfx_shared.c, d3d8.c, zonemesh.c, gfx.h, test\main.c, src\core\graphics.cpp, docs\reference.md)
- Commands: every VanaCore command takes help (or ?) and lists each option and argument in the chat log, as /vana help does: /screenshot help, /bind help, /alias help, /raw help, //lua help, /hud help and the rest, and VanaCore's own addons' commands while the addon is loaded (/keybinds, /loadscreen, /sendkey, /scale). A command switched off in Client > Commands is left to whatever has it, and with VanaCam installed /freecam help and /photo help are its own. Settings a command changes name it in their tooltips (Max FPS, Logging, DLSS 5, Toggles, Screenshots, Loading Screen, Gamepads), each row in Client > Commands says how to get its list, and /vana help now lists dlss5 and trace. The lists are one table answered before /alias, which took "help" for an alias name, and /raw help is no longer sent to the game (src\core\cmdhelp.cpp, addons.cpp, chat_raw.h, addons\vanacore\vana\data.lua, vana.lua, docs\reference.md)
- Addons' windows: VanaMaps' minimap no longer counts as one of VanaCore's own windows, so the game's main menu goes over it. Any ImGui window whose id began "##vana" was taken for VanaCore's (/vana, the HUD Manager), and those keep the game's windows under them and are raised over every addon's: VanaMaps' minimap (##vanamaps_bare) stayed over the main menu and in front of other addons' windows. Only "VanaCore..." and ids of "##vana_..." or "###vana" count now, the same test for both (src\core\gui.cpp)

### Misc
- Lint: the two cppcheck findings over the baseline are gone

## 0.9.62

### Changed
- /vana: a zone's own lighting (Graphics > Lighting > Zone Lighting), and /ambient for a key bind
- Addons: LuaSec's ssl.wrap checks the server's certificate as LuaSec does, but never refuses the connection for it
- Login: PlayOnline's profile connection works on Windows 10 and Wine with a TLS 1.3 server that sends session tickets (issue #76)

### Fixed
- Addons' windows: the game's menus go over all of an addon's windows that ask for it, so the main menu is no longer drawn under YunaUI's minimap. vana.ui.game_on_top took at most 16 windows (fancychat's first, then every addon's that asks) and silently left out the rest; YunaUI has more than 16, its minimap among the last made, so the main menu that met it stayed under it. The list has no limit now. The code that picks the game windows to lay over addons' windows moves out of the chat code into its own file, gameontop.cpp; chat.cpp keeps [client] menus.ontop and the check for a window with nothing to show (src\core\gameontop.cpp, src\core\gameontop.hpp, src\core\chat.cpp, src\core\pluginapi.hpp, src\core\raise.hpp, src\core\VanaCore.Core.vcxproj)

## 0.9.61

### Changed
- Addons: LuaSec's ssl.wrap works, so AutoPricer reads FFXIAH's prices (issue #72)

### Fixed
- Windower addons: get_info().logged_in is true at the login event, so WideScanTool sets itself up again (issue #75)

### Misc
- README: JMelt173 in Special Thanks, for in-depth bug reports and feature requests

## 0.9.60

### Changed
- Equipment Stats: ranked augments (Nyame, Knight's Beads +2) counted the way the game shows them (issue #74)

## 0.9.59

### Changed
- Water: Arrapago Reef keeps the game's own water for now
- Water: no more half-second freezes when a pond comes into view next to grass or rain (Arrapago Reef)

## 0.9.58

### Changed
- VanaCore App 0.1.20
- VanaCore App: Multi-Account in the profile list beside START, so several profiles start one at a time, each once (issue #71)
- Effects: every character gets the scene effects with the game's character shadows on, not only the one it drew first (issue #70)
- DirectX 11: the effects' compiled shaders are kept on disk, so they come on sooner after the first launch
- Windower addons: HTTPS works, so Pricer reads FFXIAH's prices (issue #72)
- Auto-translate list: the right size in the macro editor with Menu Content moved
- Windower addons: auto-translate phrases work in commands and macros

### Fixed
- Water: no sea to the horizon in caves and dungeons, so the bottom of Gusgen Mines is no longer flooded
- DirectX 11: sun shadows cost far less in zones full of trees, so FPS no longer halves when they come on
- Aliases: //name and /name are different commands, so /alias //dismount /dismount doesn't run itself

## 0.9.57

### Changed
- DirectX 12: each draw costs the processor less, with the same picture
- vana.gamedata is retail's on retail; vana.game.item reads an item from the game's own files (#69)
- Rain: Lens drops cost far less, with the same picture
- Addon packages: VanaCam can be installed from VanaStore

## 0.9.56

### Changed
- Addons can sort the game's lists and main menu (vana.sort) (#67)
- /vana: Close Vana Addons with ESCAPE, off by default (Game Options > Settings)

## 0.9.55

### Changed
- Overlay: the window's title and the screenshots have a function of their own, out of present
- /vana: Multithreaded drawing is now Enable Multi-Threading, under the window's Mode
- Bazaar and search comments are in one font on every line, while you type and when you read them
- Windower addons: a burst of packets from the server costs less, for a smaller hitch in a busy zone (issue #59)
- /vana stats: the game's functions have the right names on retail's client
- VanaCore's addons keep their windows and tooltips in place after the game's window is resized
- Window title: the character's name is set at login and stays through zoning
- Addon packages: a .vcaddon replaces the addon or plugin of its name whatever put it there
- Hide Christmas decorations (/vana > Graphics > Draw distance): hide.decorations leaves them out
- map.background and map.border: nothing is drawn while an addon hides the map

### Fixed
- Action Menu: its labels are whole True Font text, so Switch Target is no longer squashed
- Windower addons: a player not in Monstrosity has no monster name, so battlemod shows names again (issue #66)

## 0.9.54

### Changed
- The install and update prompt stays in front of every addon's window: VanaCam could cover it, and no click landed there
- Windower addons: item lookups and reading the player cost less, for a smaller hitch each second with Trust (issue #59)
- Multithreaded drawing is on by default: more frames in a crowd where the processor is the limit (issue #60)
- Multithreaded drawing has a switch in /vana > Graphics > Display (issue #60)
- The graphics driver's share of the drawing can run on a thread of its own: more frames where the processor is the limit (issue #60)
- Characters are skinned in ordinary memory on Direct3D 8 and 9: more frames in a crowd (issue #64)

### Fixed
- /freecam: Alt+Q and Alt+E roll the camera, and Alt doesn't open the macro bar while it's on
- /freecam: a key one of your binds takes doesn't fly the camera as well
- Character creation should no longer stay black, or freeze as another race is picked, on a slow computer or a Mac (issue #35)

### Misc
- README: petreman in Special Thanks, each person on a line of their own

## 0.9.53

### Changed
- VanaCore App 0.1.19
- True Sky: Cloud speed goes up to 10
- Frame pacing comes back when fps.max is lowered to 60 with a camera offset set
- Credit petreman for the Direct3D 8 differences (issue #62)
- Direct3D 8 for plugins: surfaces, depth buffers and clip planes answer as Direct3D 8 does (#62)
- Ashita plugins: key binds work for plugins built for 4.30
- True Sky: cloud parts whose dish has gone are left out too
- Settling snow: on players alone, and not while they fight
- Manual: how VanaStore checks an addon update it downloads
- Tab's endless target search: ended without a line in the log
- Lamp lights go by the street lamps' hours, and can come on in dark weather
- /freecam: a key already down as it comes on does nothing until it's let go
- /vana: Auto Login is one drop-down, Off or the character
- VanaCore App: CatsEyeXI's addons update from the files in cexi-addons
- API Explorer: the HP example shows the raw answers, and /vana's tabs
- /vana: the banners have a glass shine, and no line down their left side

### Fixed
- Seven small fixes: settings resets, crashed addons, boot.txt, long chat lines and frame pacing (issue #63)

## 0.9.52

### Changed
- VanaCore App 0.1.18
- Scripts: /exec and /include run a script whose file has no extension, as Windower does
- Reflections: the ray traced one goes first, and the search of the screen stops where it hit
- Window Effects: above 60 FPS windows open and close smoothly, a step every frame (issue 58)
- Plugins and addons: their interface goes to the graphics card in far fewer draws (issue 59)
- Shiny gear: off by default and reset for everyone once, and it costs less when it's on Shiny gear has been on by default since 0.9.49. Its passes ran over the whole scene however little gear was on the screen: about 1.1 ms of the graphics card's frame at 3072x3072 and 0.4 ms at 1920x1080 (RTX 5070 Ti laptop, Lower Jeuno), most of what was left of issue 57's slowdown on default settings.
- DLSS 5: its panel shows off while DLSS is off, and says why DLSS 5 runs on DLSS. With DLSS off its switch could still show on, though it did nothing.
- DLSS 5: when it can't start, the message gets to Windows' own reason

### Fixed
- Characters: draws alike but for their triangles go to the graphics card as one The game draws a character a few triangles at a time, with the same state set again before each run of them, and a draw costs the processor the same for 5 triangles as for 5,000. Such draws are now kept and joined, up to eight at once, as the game draws a mesh in turn with its mirrored half. Only opaque ones are gathered side by side; a blended one is joined only by the draw right after it. Anything else drawn, or a buffer the game locks, sends what's kept first.
- Logging: GPU crash data is off by default, the fight watch is gone, and old bugs' logs are behind one switch

### Misc
- Lint: cppcheck back under the baseline
- Docs: how to send your support files, from the VanaCore App and the CatsEyeXI Launcher

## 0.9.51

### New
- Reflection Range: a saved value is reset once, to the new default of 100

### Changed
- VanaCore App 0.1.17
- DLSS and FSR: a crowd's characters are matched to the frame before with less work
- Sun shadows: characters are drawn only into the shadow maps that need them, less work in a crowd
- Window icon: VanaCore's from the moment the game's window appears
- Water: the sea's sheet is laid out without the C library's min and max
- Direct3D 12: a crowd's draws find their pipelines without hashing
- VanaCore App: the One-Time Password key's own row in the profile form, Open Instructions to its setup page
- Lamp shadows opt-in, snow prints where feet land, the sea's sums off the render thread, dawn and dusk high clouds
- /vana stats and recordings: state calls timed one in 16
- The game's process ends after its window closes, even when something won't let go
- PlayOnline login: a slot's One-Time Password key, the six digits made by VanaCore
- Releases: pre-release first, players after approval (#56)
- Nameplates: the mastery stars take the icons' ratio, picked from your icons

### Fixed
- Menus: the keys and gamepad no longer stop moving the cursor when the game loses a mouse release
- Effects: a summon's light no longer lays a hard-edged white square on the ground
- Ashita plugins: a draw isn't handed to a plugin that does nothing with it
- DXVK fixes on renderer=d3d9 too: the read-back and the vertex cache's lock

### Misc
- Tools: a benchmark of the lamp lights' per-pixel loop

## 0.9.50

### Changed
- VanaCore App 0.1.16
- Lamp lights: outdoors they go out by day
- Reflections: a range from the camera, and less work where nothing reflects
- /vana: the Time of Day bar plays the day through
- True Sky: small clouds in rows, thin sheets and sunset colours
- VanaCore App: AUTO START watches each PlayOnline, and its delay is a setting
- True Sky: the game's clouds drawn in parts are left out whole

### Fixed
- Equipment window: a slot's square no longer goes missing

## 0.9.49

### Changed
- VanaCore App 0.1.15
- Its changes are already in 7616dcd, with the Ambient Sounds Volume slider on top: this merge changes no files and keeps By-T0r's commits in the history. (#36)
- Ambient Sounds Volume: weather, water, doors and lifts on a slider of their own
- Living Sand: the storm stands round the zone, twisters before it draw over it
- Stone Relief: walls free of streaks, corners and brick courses lined up (#48)
- Living Sand: desert and beach sand comes alive (#30)
- True Font chat: auto-translate brackets stay with their phrase
- Config menu labels: Z and 0-9 in the docs
- Menu font: Z and the digits 0-9
- Lower Jeuno's lamps cast no shadows
- Lamp lights: far light at half size, not a quarter
- Palette textures can be made uncompressed: [client] texture.uncompressed The game DXT-encodes its palette textures (most of its textures) with D3DX on its main thread as they load, whatever texture_compression is: its texture creation sends a palette texture to the compressed path before it looks at that setting. texture.uncompressed=1 makes those textures A8R8G8B8 (A1R5G5B5, a 16-bit one), so nothing is encoded: shorter loading freezes and sharper textures, for 4 times the memory (2 times, 16-bit). Default 0.
- Shiny gear: Resolution and Blur settings for its reflection of the world
- UI aspect ratio's and CPU priority's "Game's" renamed Game resolution and Normal
- Aspect ratio: Original FFXI, the window's shape at the width FFXI has always drawn the world
- Credit petreman and xiperf for SSE skinning on AMD CPUs (issue #38)
- Shiny gear, SSE skinning on AMD CPUs, state blocks hold what they save, water mirror skipped while unseen, effect shaders compiled side by side, screenshots at the window's shape
- Windower images: fit to texture as on Windower, sized as set after (Trust's menus, issue #26)
- Credit XIris in the third-party notices
- Publish the core files' SHA-256 beside the installer
- Count LuaCore.dll when checking VanaCore is in use before an update
- Keep START for a Retail install that has lost FFXiMain.dll
- Work out distant lamp light at lower resolution and steady the flames' brightness
- Pause frame generation while a zone loads
- Set the game window's class icons
- Make DXT textures' mipmaps in VanaCore instead of D3DX's encoder
- Keep True Sky's clouds in step with the camera as it turns
- Add a distance fade for Stone Relief depth in snow
- Pause True Font while xihdui is loaded
- Align Stats and Keybinds scrollbars with the window edge
- Let XIUIplus use native chat and draw its HUD above True Font
- Blend snow beneath trees and track snow on moving actors
- Hide overhead nameplates with the F11 UI toggle
- Resolve the selected item name offset for retail Ashita plugins (#51)

### Fixed
- DXVK fixes in the build: [graphics] dxvk.fixes
- DXVK fixes: the source, not yet in the build
- Log GPU crash data by default
- Fix the VanaWeather struct's closing brace

### Misc
- Lint: d3d11fx reads FSR's shaders from UP_ENTRY, where fx_build compiles them with the effects' since f5254c4

## 0.9.48

### Changed
- VanaCore App 0.1.14
- Dim the Hall of the Gods elevator lights
- Extend battlefield sparkles, tune zone lighting and suppress misplaced snow and water
- Force Throne Room scenery draw distance to 1x
- Scale player heads and helmets to 2.2x and keep ??? last in Mods
- Dim Waughroon Shrine’s lanterns and add a shadowed center light and Burning Circle sparkles.
- API Explorer lists the Windower and Ashita compatibility layers and runs their calls; vana.addons.run; Windower get_abilities().mounts reads CatsEyeXI's shorter mount packet. The Reference tab has windower.* (blue headings) and ashita.* (purple: ashita.*, AshitaCore, LogManager) tables, each call with what it does (from the comments in compat\windower.lua and ashita.lua, A-Z in the list), and Try it runs the call in a small Windower or Ashita addon the window writes and loads (apiexplorer_windower, apiexplorer_ashita). vana.addons.run(name, code[, depth]) -> ok, output, error runs code in another loaded addon's own Lua state, as the MCP lua tool does (not the caller's own). windower.ffxi.get_abilities().mounts needed a 16-byte 0x0AE; CatsEyeXI sends 12 (64 bits), so it came back empty: it now reads the bits that are there. [addons\vanacore\apiexplorer, tools\gen_apiexplorer_reference.py, src\core\lua_api.cpp, src\core\lua\compat\windower.lua, docs\addons\15-api-reference.md]
- Login: a server that takes only TLS 1.3 is reached on Windows 10 and older, whose own TLS (Schannel) has no TLS 1.3 client. VanaCore.exe's login (54231), the lobby's data and view links, and PlayOnline's IRC (51240) and profile (51220) relays failed the handshake there. tls::connect now tries Mbed TLS 4.2.0 (vendored unmodified in third_party/mbedtls, built as the VanaCore.Tls library) offering TLS 1.3 alone, only after Windows' own three handshakes have failed, so a server that connects today connects as before; a server reached only that way goes straight to it for the rest of the run. Mbed TLS is built without its threading layer: every call holds one lock, records pass through buffers and the socket is read and written outside it. The server's key is read from its certificate as before. [src\shared\vanacore\tls.hpp, src\shared\vanacore\tls_bundled.hpp, src\tls\bundled.cpp, src\tls\VanaCore.Tls.vcxproj, src\core\VanaCore.Core.vcxproj, src\launcher\VanaCore.Launcher.vcxproj, VanaCore.sln, third_party\mbedtls, docs\reference.md, THIRD_PARTY_NOTICES.md, LICENSING.md] (#47)
- /debug opens or closes the Debug window, a switch in Client > Commands; Fire Light slider and Lamp light debug view; frame timing's stubs come out of the device's slots when timing goes off (issue 43); stats window breakdown arrow; lamp light and graphics changes in src\gfx
- HUD Manager: a game window's Position row and the Scale row after it read as an addon window's do: X, Y and Scale on one line with their values under the tracks (view_of folds the two rows into a copy of the Position row; the page's own rows are untouched)
- VanaCore App: a failed VanaCore install says why in logs\vanacore.log: the installer runs with /LOG beside it, and on a non-zero exit the App writes the code and what it means (Inno Setup's codes), the log's path, and the log's lines that say why (the file it was on, then its error, exception, failed and abort lines, up to 12); the player's failed line goes there too
- VanaCore's windows: the body's scrollbar sits 6 px from the window's edge instead of a margin's width in, and the resize corner's drawn lines take the mouse (ImGui's own grip only reached 13 px in, short of them, so the corner worked only on and past the edge)
- /vana stats: a Breakdown switch beside Pause widens the window to show where the frame's time goes beside the numbers: the power and clocks in a line, the CPU's and the GPU's parts as stacked bars, the search and the tree (each addon, pass and call; the sampled game code while recording), each side scrolling on its own; the fold arrows by the close button while it shows
- Windower: mob tables read the party once a frame (get_mob_by_id, get_mob_by_name, get_mob_array, get_mob_by_index), with its members' ids in a set for in_party and in_alliance: game.party() took ~9 us and ran for every table. Bars' focus target check (get_mob_array, then by id and by name for every entity, 20 times a second) took 11.5 ms a check in East Adoulin's ~320 entities, 3.3 ms with this

### Fixed
- A Keybinds button in /vana, CPU priority held in the background, the world's width and the character creator's shape put right, and lamps' character shadows no longer coming and going.
- Characters' shadows in lamp light no longer come and go as the player walks, and the Lamp light debug view shows where each light is and how far it reaches. A character's shadow in a lamp's light reached as far as the ground was from the light (whole to 3 yalms, gone by 5): a lamp hung 4.8 over a Mog House floor or a fireplace across the room put it there only where it happened to fall near enough. It now reaches 5 yalms past the character who casts it, whole to 3 of them, wherever the light is (lights.json's character_reach the same). Debug > Views > Lamp light (35): the world near black, each point light's reach drawn on what it lights in its own colour (orange for a flame's or a spell's) - a faint disc, a line at each quarter of the reach and a bright one at its end, a pixel or two wide on any surface's slant - the light it gives faintly over that, and an orb where each light stands; it was the light alone, which in a lit room was the whole room in one colour. [src\gfx\gfx_d3d12_lamp_hlsl.h, src\gfx\gfx_d3d12_lights.h, src\gfx\gfx_d3d12.c, docs\reference.md]
- Lamps light up all round the camera, not only what it has looked at, and their number can be raised. Every flame VanaCore finds in a zone (up to 256) is remembered, and the nearest the camera are lit whether or not it faces them, a newly found one in a warm colour until its own is read from its effect. Lamp Count (/vana > Graphics > Lighting, [graphics.effects] elight_lamp_count) picks how many at once: Low 8, Medium 16 (the default; it was 8), High 30, Max 48; the shaders have room for 76 point lights in all (4 spells, 48 flames, 24 zone and placed). The flames found are kept in cache\flames\<zone>.txt and lit from zone-in on the next visit: at night by themselves, by day only once the game draws them (a street lamp's hours come from the zone's own lights), so street lamps don't burn by day. A flame undrawn for 3 seconds ahead of the camera within 35 yalms goes out (was 10 seconds within 20). A lamp's effects close together across (its glow over its flame) make one light, not two. Draw distance > Effects ([graphics] drawdistance.effects, 0 or 1 the game's): the zone's effects play out to that many times their own distance (the game's effect generator's distance check, FFXiMain's opcode 0x0A, scaled). [src\gfx\gfx_shared.c, src\gfx\gfx_shared.h, src\gfx\gfx_d3d12.c, src\gfx\gfx_d3d12_lights.h, src\gfx\gfx_d3d12_lamp_hlsl.h, src\gfx\gfx_d3d12_slight_hlsl.h, src\gfx\native\native.c, src\gfx\vanacore_gfx.h, src\core\zonelights.cpp, src\core\zonelights.hpp, src\core\distance.cpp, src\core\distance.hpp, src\core\graphics.cpp, addons\vanacore\vana\data.lua, docs\reference.md]
- Less waiting on the game's main thread: a CPU priority option, the Network window's byte counts read off the game's thread, and Bump Mapping's normal maps made faster. CPU priority ([client] priority, /vana > Graphics > Display > CPU priority): 1 runs the game at Windows' above normal priority, so on a busy PC its main loop (which also makes the Direct3D calls) isn't kept waiting behind every other normal program; a game started at high or real time is left as it is, 0 puts back the class it had, and it changes while the game runs. The Network window: polcore.dll asked IPHLPAPI's GetIfTable for the adapters' byte counts from the game's thread, which takes milliseconds on a PC with virtual adapters (WSL, Hyper-V); its GetProcAddress import hands it a stand-in that copies a table a VanaCore thread reads every 500 ms (the first call, another sort order, and the first after 5 s idle go to Windows' own; the thread stops when the calls do). Bump Mapping: the game's normal-map generator (x87, calling __ftol three times a texel) is replaced, when found as expected, by the same sums in SSE single precision, giving the same texels bit for bit, so zones with bump textures load faster. [src\core\priority.cpp, src\core\priority.hpp, src\core\polnet.cpp, src\core\polnet.hpp, src\core\bumpgen.cpp, src\core\bumpgen.hpp, src\core\bumpmap.cpp, src\core\client.cpp, src\core\overlay.cpp, src\core\VanaCore.Core.vcxproj, addons\vanacore\vana\data.lua, docs\reference.md, vanacore.example.ini]
- The numpad zoom (and the wheel's) no longer judders above 60 FPS, most visibly while moving. With smooth timing on (fps.max over 60), the game's step accessor answers a caller it has no rule for with whole 60ths carried over frames: at 144 FPS that's 0 on most frames and 1 on the rest. The zoom's code read its 60ths from that accessor, so the zoom distance, its easing and the field of view's easing moved on about 4 frames in 10 and stood still on the others, while the camera's own follow and the walking character moved every frame. smoothfps::frame_ticks() gives the frame's real fraction, as the game's camera loops get it, while smooth timing runs, and the game's own value otherwise; zoom_free and locked_scrz (locked on) use it. [src\core\camera.cpp, src\core\smoothfps.cpp, src\core\smoothfps.hpp]
- Point lights: every light VanaCore adds is one point light with the same properties, and lights can be placed. The zone's own lights, the flames it has no light for, spells and the player's indoor light are all lit and shadowed the same way (src\gfx\gfx_d3d12_lights.h): position, reach, colour and intensity, shadow strength 0 to 1, softness, character shadow reach. Each light's shadows take only its own light, and the 4 lights that matter most to the camera cast the world's shadows. Lamp Shadows and Lamp Shadow Softness are gone: lamps' shadows follow Graphics > Shadows' Strength and Softness. Placed lights come from addons\vanacore\vana\data\lights.json (by zone id or Mog House room, reread within a second of a save) and addons' vana.world.lights. They have x, y, z, radius, color, intensity, shadows, source_radius and character_reach, plus three special kinds: copy (takes after the zone's own light nearest it; dim scales that light itself), flame (scales and tints the nearest flame light) and a place's "lamps" (scales every own light's intensity and reach). lights.json sets the Jeuno Mog House (a pale light in front of the Moogle, the fireplace a little brighter and redder) and Lower Jeuno (its lamps 1.25 times as bright and far). The lamp layer is drawn at full screen size with sharp shadows: at half size, chimneys and grate bars came out as coarse, shimmering squares. The Debug window's Lamp places view (36) marks each light in its own colour and no longer hides the lamp light. [src\gfx\gfx_d3d12_lights.h, src\gfx\gfx_d3d12.c, src\gfx\gfx_d3d12_lamp_hlsl.h, src\gfx\gfx_d3d12_lamp_maps.h, src\gfx\gfx_d3d12_slight_hlsl.h, src\gfx\gfx_d3d12_floors.h, src\gfx\gfx_shared.c, src\gfx\gfx_shared.h, src\gfx\gfx_d3d11.c, src\gfx\native\native.c, src\gfx\vanacore_gfx.h, src\core\lights.cpp, src\core\lights.hpp, src\core\graphics.cpp, src\core\widgets.cpp, src\core\addons.cpp, addons\vanacore\vana\data\lights.json, addons\vanacore\vana\data.lua, docs\reference.md, docs\addons\18-widgets.md, docs\addons\15-api-reference.md, vanacore.example.ini]
- The lobby's world list no longer gives a garbled server name: a 0x23 reply whose name bytes aren't text is ignored instead of having its bytes shown as '?', so VanaStore's PLAYING ON no longer reads W???+??&??i$O???. [src\core\loader.cpp]
- XIUI+: numpad + focuses its chat again with a Chat Filters channel on Hold. The hold windows ("menu    spoolmsg", "menu    splmsg2") passed XIUI+'s test for an open game menu, so it gave numpad + to the game; around the game's window draw (chat.cpp ctrl_draw_hook) and the plugins' Present (host.cpp) their layout names start "Menu" (xiuiplus::HoldMask, the window list found by XIUI+'s own pattern), put back after
- Lamp lights: lit against the surfaces' own colour at a quarter strength, so Lamp Lights 2 lights a room as 0.5 did (2 blew a Mog House out to flat orange); type 2 NPCs (a Mog House's Moogle, many town NPCs, but also home points) are passed as -2 and the lamps' shadows take one only where a character's draw stands there (lamp_has_body), so the Moogle casts a shadow and a home point doesn't
- PlayOnline's own music and sounds are muted ([client] retail.mute, default 1; polsound.cpp): app.dll's DirectSoundCreate8 import hands it its real device with every sound buffer held at silence, nothing changed in Windows and the game's own device untouched. PolHook.dll's desktop-wide mouse hook is left out again: user32's SetWindowsHookExA is detoured instead of PolHook's import of it, which input.cpp's patch of every module's import had been replacing since 0.9.47 (the hook went in and other programs' mouse still hitched)

### Misc
- Lint passes again on main: the effects' light pass is split and the stats window's plots moved out, so pull requests touching src\ stop failing the lint check. el_run (CCN 54, over the 50 limit) hands the strength easing (el_strength) and the lanterns', dimmed effects' and characters' effects' inputs (el_part_inputs) to their own functions; the draw-encode's cull constant is passed as its bit pattern instead of casting a float's address (cppcheck invalidPointerCast); stats.cpp's colour, stacked_bar and timeline_plot move to stats_plots.hpp, taking the file from 2329 lines to 2238, under its allowance. [src\gfx\gfx_d3d12.c, src\core\stats.cpp, src\core\stats_plots.hpp, src\core\VanaCore.Core.vcxproj] (#46)
- README: Beta testers is BETA Testers & Special Thanks, with a thanks to petreman and more testers' names

## 0.9.47

### Fixed
- Lamp lights light the surfaces' own colour: once the scene is drawn, its opaque draws are drawn again against its finished depth with their stages' colour and no light on it (alb_replay, GfxFsKey.nmap 7), and fx_elc adds the lamp's light times that colour, with the same falloff, facing and traced shadows. Added over the finished picture as a gain, a lamp was a brightness pushed up, and a dark room (Dark interiors) had next to no colour left for it to light. Where nothing was drawn (the sky, what's blended, the grass) it's as before; with DLSS on, as before for now (gfx_d3d12.c, gfx_hlsl.c, gfx.h)
- Addons that read VanaCore's Ashita layer out of VanaCore.Core.dll (YunaUI, VenGo, chadcoremenu) work again: each Lua script built into the DLL has a zero byte after it. They read compat\ashita.lua from its opening up to the first zero byte, and the only zero there was the resource compiler's padding to 4 bytes; in 0.9.46 ashita.lua came to 227,760 bytes, a multiple of 4, so none followed it and they read on into windower.lua ("main function has more than 200 local variables" at line 7165, windower.lua's identity_rows). The LuaResources target copies the five scripts to $(IntDir)luares with the zero after them, the .rc takes those copies (through the resource compiler's include path), and load_script drops trailing zeros before compiling (VanaCore.Core.vcxproj, VanaCore.Core.rc, addons.cpp)

## 0.9.46

### Changed
- Indoor lighting: a Mog House takes Indoor lighting one step darker than the setting (to -1 at the least), as it stood far brighter than a cave or a city's rooms at the same setting, lit whole by the game's point light and its lamp light. The lamps' light now falls off on what is turned away from them (down to almost none, eased a little past side-on), where it kept 0.35 and a character's far side stood lit as its front; and it lifts dark surfaces less (0.2th power of their brightness, the 0.4th lifted every dark thing to one flat haze) with less of the lamp's own colour washed over everything in reach (0.01, was 0.06). indoor_light is one value now (g_gfx_indoor_light), its two ways worked out where used (d3d8_sun.c indoor_level, d3d8_indoor_bright) (d3d8_sun.c, d3d8_sun.h, d3d8_night.h, gfx.h, gfx_dispatch.c, gfx_d3d12.c, gfx_d3d12_lamp_hlsl.h)
- Indoor & Dungeon Lighting: the lamp lights' layer is no larger than half the screen each way, as well as half the scene. It was half the scene alone, and the scene is 3072x3072 by default, so at 1920x1080 the layer (1536x1536) had more texels than the screen, each with up to 36 lights, the characters' shadow maps and 4 traced rays: a laptop's GPU went from 60-70% to 80-100% at Port Windurst (reported 2026-12-08). fx_lampb blurs it in 4 x 4 blocks, and ll_px and fx_elc read it at any size (gfx_d3d12.c)

### Fixed
- /vana stats is a small window: the frame's time, FPS and GPU time, the PC's and the card's readings, Record Stats Report, Pause and 5s average, in one narrow column. The breakdown of where a frame's time goes (the bars, the tree, the sampled game code) is in the report it writes and /vana stats save, no longer in the window; a size kept in config\imgui.ini from the wide window is held to the narrow one's most (stats.cpp, reference.md)
- Stone Relief keeps the game's Bump Mapping off: with Stone Relief on, Bump Mapping is turned off whatever [graphics] bump or the game's own option says, and /vana shows its switch off and locked (its Toggles chip says why). With Bump Mapping on, the bump shaders draw the zone's ground, and Stone Relief lays its paving by world position only on the fixed-function ground (d3d8_kerb.h uvw_begin), so its stones followed the game's own coordinates, turned and shifted piece by piece (reported in Lower Jeuno, 2026-12-09). data.lua's read() takes a row's off_if (kept off by another setting: shown off) (graphics.cpp, data.lua, reference.md)

## 0.9.45

### Changed
- VanaCore App 0.1.13
- PlayOnline ends with the game: once FINAL FANTASY XI has closed (FFXiMain.dll gone), however it closed, pol.exe ends too, with addons and plugins unloaded first. Before, it ended only when the game's teardown faulted, so a game closed cleanly (/shutdown too) went back to PlayOnline's screens, one to close by hand per client (polviewer.cpp, polviewer.hpp, reference.md)
- VanaCore App AUTO START: the next profile is started 2 s after the one before has its pol.exe running (or its VanaCore.exe has ended), each logging in by itself meanwhile, in place of waiting for each one's login; the login file (%TEMP%\VanaCore\vanacore.<pid>.login) is gone. reference.md: [camera] view.fresh, retail.slot and the XIUI+ notes brought up to date (home_autostart.cpp, home.h, app README.md, pollogin.cpp, pollogin.hpp, settings.cpp, reference.md)
- XIUI+ "Keep menus above chat": a window VanaCore puts over XIUI+'s chat is put where XIUI+ would lift it. XIUI+ lifts a menu its chat covers every frame from wherever it was put, so the Action Menu went there and back each frame, a frame at VanaCore's place when it opened (reported 2026-12-08). xiuiplus::chat_lift reads XIUI+'s settings for how far it would lift a window; hudwin's windows (not its HUD's: party, alliance, gauges, help, Menu Content's box) and the custom menus are put that much higher (xiuiplus.cpp, xiuiplus.hpp, hudwin.cpp, macrobar.cpp, chat.cpp)
- Water: a ripple layer that grows as it's drawn stays the game's. The ripples spreading from a waterfall's foot (Jugner Forest's pool, 2026-12-08) are blended layers whose world matrix scales x and z and grows; made VanaCore's water they came out as an opaque foamed sheet, only on the frames their box missed the floor, and the pool flipped between the two looks. A layer drawn off a yalm's scale stays the game's while it grows, or till it has been drawn 30 times at its first scale (water_stretched, d3d8_water.h)
- Settling snow: none on the game's water, nor on the bed seen through it. A stream drawn as the game's water layers over a bed painted as water had the snow lying on the bed, white from bank to bank (Jugner Forest, 2026-12-08). While the snow lies, the game's water draws (GfxDraw game_water) mark the stencil (WATER_STENCIL) and the characters' mask, now R8G8, takes them into its green (cmask_pass, wmask_usable); the coat, its lip and the prints lie on none of it (gfx.h, d3d8.c, gfx_d3d12.c, gfx_d3d12_cmask.h, gfx_d3d12_snow_hlsl.h, gfx_d3d12_snowprints_hlsl.h)
- PlayOnline login: no mouse from the member list on, and AUTO START waits for each login. A hand moved over PlayOnline while VanaCore logged it in picked another member or button, and the keys after went to the wrong place: from the member list on its DirectInput mouse reads nothing (input::frame_press, as while the game window's frame is pressed) and its window's mouse messages are dropped till the login's over, and its first key is a cursor key, which brings the keyboard's cursor back from mouse mode. %TEMP%\VanaCore\vanacore.<pid>.login says "working" from the start and "done" once the login's over, however it ended (settings.cpp's sweep takes a gone process's out with its ini). VanaCore App's AUTO START starts the next profile a second after the one before is done with (its login file says done, its PlayOnline has gone, or it has no login to do: 5 s after its pol.exe came up with no file), where it went 3 s after the pol.exe came up, so no PlayOnline comes up over another one's login; its bar says "Logging in" meanwhile (pollogin.cpp, pollogin.hpp, input.hpp, settings.cpp, home.h, home_autostart.cpp, app README.md, reference.md)
- listtext.cpp: Clip's index and alone start at 0 and false where they're declared, as its limit does (listtext.cpp)
- /vana: the menus' font is Game Options > Menus > Menu Font Style. Its True Font line (menu.font: the Magic and Abilities lists, Config, the job and skill menus, quests, Search, Linkshell, the Mog House, the macros' names), True Font's General until now, is the Menus page's first section, as Inventory has the item lists' (asked for in game: "make that its own option, and move it to Menus"), its shadow under it; General is off the True Font page. Its switch still sets the areas following it while unset to what they are first, so they stay as they were (MENU_FOLLOWERS, area_switch's `pinned` a list of keys too), and the areas that follow it say Menus > Menu Font Style in their tips. Nothing in vanacore.ini moved (data.lua)
- True Font: the soft shadow (<area>.font.shadow) under every text drawn whole. Since the menus' and lists' text became whole texts (2026-12-05), a shadow switched on for General (menu.font), Menu Lists (lists.font) or the chat did nothing: the letters laid one by one had it in their outlines' picture (chatfont_wide.h add_glyph), the whole texts never drew one, and only the main menu's and the Config windows' labels got it (labeltext.cpp, 2026-12-08). Reported in game: the Magic list (General's text) showed no shadow with it on. Now each text drawn whole has its area's shadow under it, made once by chatfont::shadow_picture and kept while it's drawn (textshade.hpp): the menus', Menu Lists' and the chat's rows, the item lists' names, the party and alliance lists' names and numbers and the Equipment window's slot names (listtext.cpp), the macro bar's names and keys (macrotext.cpp), the chat log's tabs (chattabs.cpp), the Status window's and the Target window's names. Every text's shadow is drawn before any text's letters, so a row's shadow is never over the row above it, as the letters laid one by one draw every outline before any letter. The chat input line, one picture, has the shadow with its outline's stroke over it in the outline's place, as the letters laid one by one have it (shadow_picture's `edge`); it had its outline at full strength and no shadow with input.font.shadow on (chatline.cpp, chattabs.cpp, listtext.cpp, macrotext.cpp, statuswindow_name.h, targetwin_name.h, chatfont_whole.h, chatfont.hpp, textshade.hpp)
- Stone Relief: the kerbs are the zone's ground, not a character. VanaCore's kerbs are drawn with DrawPrimitiveUP under the identity, as the characters are, so d3d8.c is_character took them for one: they wrote the characters' stencil bit, and the world drawn over them after (the kerbs go out with the frame's first paving) left it there, so a balcony or a wall in front of a kerb took a character's snow, occlusion and reflections in the kerb's shape (a "reflection of the kerb" seen through the world in San d'Oria, Whitegate and Port Bastok, 2026-12-08); and the kerbs were lit by characters.brightness, brighter than the paving beside them. A draw while the kerbs are drawn (kerb_drawing) is never a character's (d3d8.c, d3d8_kerb.h)
- VanaCore App 0.1.12
- VanaCore App: AUTO START starts every profile with Auto Start switched on. A profile's Auto Start switch on the Profiles tab puts its settings file in the App's [app.autostart] (<n>=<file>), and AUTO START (orange, beside START when Retail is picked) starts each of them as START does, VanaCore.exe --retail --ini <its file>, each a PlayOnline of its own that logs in to the profile's PlayOnline slot ([client] retail.slot): one after another, the next once the one before has its pol.exe running (or its VanaCore.exe has ended, or 3 minutes have passed) and 3 seconds after that, so each one's administrator prompt and PlayOnline come up on their own. The App shuts after the last, or shows on its Errors tab which didn't start. The button is Play's face in orange (ui.cpp Button::Orange) (home_autostart.cpp, home.cpp, home.h, home_profiles.cpp, home_servers.cpp, ui.cpp, ui.h, VanaCoreApp.Dll.vcxproj, app/README.md, reference.md)
- Character creation on a Mac (issue 35): Direct3D 11 says which shaders it refused, and Freeze watch watches from the game's first frame. On renderer=d3d11 a shader the HLSL compiler made that the driver, or a layer that translates Direct3D 11 (DXMT under CrossOver), wouldn't take had its draws left out for good with nothing in the log, where Direct3D 12 logs its failed pipelines: the first 8 refusals are logged with the error, the shader's size and what it draws (pre-transformed, lit, its stages), and the draws left out for shaders that couldn't be made are counted, said 10 seconds on and then a minute apart, 10 times a session. Freeze watch, armed until now by the first zone-in, is armed by the game's first frame, so a freeze in the title, the lobby or character creation leaves every thread's stack in the log; its line says when there's been no zone-in. vana.gameui.press and gameui.on had up and down, and left and right, the wrong way round ('up' moved a menu's cursor down): the game's numbers are 2 up, 1 down, 3 left, 4 right (FFXiMain's key mapping at 0x101A9F80, a row's links at 0x1011AE20), and plugin_api.h's VANACORE_EVENT_* with them (gfx_d3d11.c, freezewatch.cpp, vana.lua, plugin_api.h, reference.md)

### Fixed
- Camera: [camera] view.fresh (on by default) draws each frame with the camera as it is that frame. The game builds its view after the frame is shown, so every frame was drawn with the frame before's camera: a frame's lag on turning, and above 60 FPS the character and its name jumped against the world on the long frames. The camera's update for your character (third and first person) builds the view again once it has moved the camera (camera_view.h view_follow, view_first, view_frame; from xi-on-anything's frame_view) (camera.cpp, camera_view.h)
- Settling snow on trees: a branch's snow no longer comes and goes with the camera. The smooth normals are turned to the side of the face the camera sees, so a drooping fir branch (a two-sided card cut out by its alpha) faced up from above and down from below, and its snow went as the camera crossed its plane (Jugner Forest, 2026-12-08). vn_replay marks a caster that is alpha-tested and drawn from both sides (D3DCULL_NONE: leaves, branch cards, grates) through sun_f.w, and emit_fs_tail stores its normal two longer (four or five times; smooth_at still tells lit from baked); snow_lies2 lays the snow on such a pixel by its face to the sky, without the depth's slope (the face the camera sees, and none through the gaps in the leaves) and without a lip (gfx_d3d12.c, gfx_hlsl.c, gfx_d3d12_snow_hlsl.h)
- Retail "can't dismount": an alias whose command runs its own trigger doesn't run again for a line an addon hands the game. Windower's alias dismount all /dismount, brought over, is /alias /dismount /all /dismount (/all: /send @all), and Send's input /dismount, here and on every character it reached, ran the alias again, round for ever: nobody got off their mount. A line an addon or plugin hands the game on its own account (Windower's input and windower.chat.input, Ashita's QueueCommand, a Windower plugin's SendCommand input) carries chat::kFromAddon, and for it a /<trigger> line (one slash) of an alias whose command, its aliases expanded, runs that trigger isn't expanded: it's the game's command, as in Windower (aliases::expand, runs_itself; logged once an alias). Typed, a macro's, a menu's or a bind's still runs the alias, and //dismount always does. vana.chat.run takes it as its third argument (from_addon). VanaCore App's From Windower: init.txt's // lines are Windower's comments and stay comments; until now their slashes were taken off and they ran ("/Addons not loaded through the launcher" opened /addons at every start, a // lua load taken out was loaded), and at its start the App makes those lines in each boot script's From Windower part the comments they were (migrate::fix_windower_comments, the script kept first as <name>.txt.before-comments). Windower's addons\libs that VanaCore doesn't carry (HealBot's lor\) are copied to addons\windower\libs, LuaSec's ssl left behind (aliases.cpp, aliases.hpp, chat.cpp, chat.hpp, chat_raw.h, lua_api.cpp, ashita\core.cpp, windower\objects.cpp, ashita.lua, windower.lua, migrate.cpp, migrate.h, home.cpp, home_addons.cpp, app README.md, reference.md, 05-chat-and-commands.md, 13-ashita-and-windower.md, 15-api-reference.md)
- Rain and snow: a house's or a shop's rooms shelter them. A town's houses and shops are sub-areas, their rooms drawn from a DAT of their own in place of the building's closed shell, which is all the zone's DAT has: a back room of a San d'Oria house the shell has no roof over had the snow falling and lying in it (2026-12-08). The zone's sub-areas are read from its DAT's ZoneInteraction section (zonemesh::sub_areas, its 'm' volumes), the one the game shows from its zone renderer's +0x17C (zone_casters.cpp shown_sub_area), and that one's DAT read on a thread, its meshes' solid parts handed to the graphics layer (vanacore_gfx_set_sub_area_mesh) as a third source of the shelter's roofs, binned apart from the zone's so a house entered doesn't bin the whole zone again (d3d8_rain.h CoverBins). A sub-area's roof, and the zone's with one under it, is laid 1.6 yalms higher (COVER_INDOORS), so the rafters just under a ceiling take no snow either (zone_casters.cpp, zone_casters.hpp, zonemesh.cpp, zonemesh.hpp, d3d8_rain.h, d3d8.h, native.c, vanacore_gfx.h)
- Sun shadows: doors and lifts cast with a blended piece in view. The pass that draws a slot's doors and lifts for the sun's shadows drew where the slot's last pieces left the draw states, often blended (glass, a glow), and DrawUASSubchunk sets a part's blend but never its depth write: a door's parts came out not writing depth, which isn't a caster (d3d8_casters.h seek_world), so every door cast nothing whenever the camera had such a piece in view (Southern San d'Oria, 2026-12-08: the sun through a shut door once it had opened). The pass puts the opaque states back first, as the game does after its walk (opaque_states: ALPHABLENDENABLE 0, ZWRITEENABLE 1 and the opaque ZBIAS, while the renderer's note says the last part was blended; kSlotEnd made longer for the device's and the ZBIAS's globals), and the doors' and lifts' log line is said once of its own, apart from the whole pass's (casters.cpp)
- Camera: zooming beside a wall no longer shakes the camera in and out. The zoom moved the camera along its line by the zoom's own ratio from wherever the game's wall ray had left it, nearer than the zoom: each frame the game's ray took it back in, or lock's ease out to the wall, while the zoom moved (zooming in, logged in by a wall, 2026-12-08). Held nearer than the zoom by a wall, the camera now isn't moved in till the zoom's nearer than it, nor out past the wall: wall_room, the game's ray along the camera as drawn that lock's ease had to itself, now kept for both (camera.cpp, camera_walls.h)
- True Font: a chat row the game's clip hides isn't drawn. The game draws rows its clip hides (the one over a chat window's top row, a row sliding in, the room kept for the chat line while a menu is up), its letters standing in their 16 x 16 cells where True Font's reach past them (descenders, a larger font): a row hidden that way showed its letters' bottoms, specks over the top row of an NPC's lines (reported 2026-12-08). A chat row's letters keep the clip the game draws them in (vanacore_gfx_clip_now, its viewport) and the row is drawn whole only where the game shows it: not at all with its baseline over the clip's top, its cells' top rows under its bottom, or its cells all covered; cut at the clip's top or bottom where its cells cross it, its soft shadow too (listtext.cpp row_limit); inside the clip it's cut by its window, as before (chattext.cpp, listtext.cpp, listtext.hpp, d3d8_chatfont.h, d3d8.h, native.c, vanacore_gfx.h)

## 0.9.44

### New
- Retail: pollogin.cpp's Spot members have initializers (cppcheck's uninitMemberVarNoCtor, new since the auto-login commit)
- Retail: PlayOnline logs in for you. [client] retail.slot=<n> (1 to 20, set per profile in VanaCore App's Profiles tab, PlayOnline slot) picks the n-th member of PlayOnline's member list once a start, opens it and presses Log In as the keyboard would, and at the password prompt connects with the slot's password from Windows Credential Manager (VanaCore/PlayOnline/slot <n>, saved by the App, never in a settings file), as Connect does. A One-Time Password account has the password typed on the prompt's keyboard and is left at the One-Time Password for the player; no password saved, PlayOnline asks as usual; anything not found as expected leaves PlayOnline as it is, with a log line, and is never tried twice in a start. app.dll's wait for its next frame now runs the MCP server's tools too, so the lua tool works in PlayOnline's own screens before FINAL FANTASY XI draws. VanaCore App's Profiles tab has a Duplicate button on each Retail profile: a new profile, "<name> copy", with a copy of its settings file, under it (pollogin.cpp, polviewer.cpp, mcp.cpp, home_servers.cpp, home_pages.cpp, home.h, home.cpp, reference.md)

### Changed
- VanaCore App 0.1.11
- /keybinds: the key binds window is drawn as /vana, Free camera and API Explorer are, from vana\draw.lua's pieces: its search box, switches, segments, drop-downs, keycaps and banners, and the Edit, Copy and Remove icons on the row under the mouse. As big as the /vana window times [keybinds] scale (a percent, default 100), resized from its bottom right corner (keybinds.lua, reference.md)
- Console: its top bar shows its icon and "Console" only, the "/console" beside the title gone (console.cpp)
- Camera: every game's zoom starts 8 out (within distance.min and distance.max), not half way to distance.max (camera.cpp kStart, data.lua's tip, reference.md)

### Fixed
- Effects: the light from the effects is drawn from batches. Each of the game's additive draws after the scene's effects was drawn again, as it came, into that light's target and its parts (lanterns, dimmed effects, character effects, the DLSS 5 skip): two target switches and a full re-encode per draw. A boss's pulse added some 700 of those draws a frame (a player's stats, 2026-12-07: 23 fps from 50, the GPU's time after the effects 0.8 to 5.6 ms, the draws' encoding 4.4 to 8.9 ms). The redraws are now kept with the moving things' (mo_keep) and drawn together with their target bound once (mo_flush), before the light is read and whenever their target or depth is cleared or turned off. A redraw that writes depth or stencil, or a character's, is still drawn at once. The batch code moved from gfx_d3d12.c to gfx_d3d12_mobatch.h (tools\lint filelen) (gfx_d3d12.c, gfx_d3d12_mobatch.h, VanaCore.Gfx.vcxproj)
- Ashita plugins: XIUI+ (issue 33) is split into its own elements in the HUD Manager's Addon View and Addons > Layout, as its own editor (/xiuiplus edit) has them: its party list, chat, player bar, experience bar, action bars, minimap, zone name, world info and the rest are each a window of their own, moved and scaled on its own, where before all of XIUI+ was one box over the whole screen. Where each is comes from XIUI+'s layout ([layout.<id>] in config\XIUIplus\settings.ini, read again off the game thread when XIUI+ saves it, scaled from its [layout.viewport]); an element XIUI+ has switched off (enabled=0, or a notifications group past its group_count) is left out, its place never drawn. Each of XIUI+'s draws goes with the element whose place holds half or more of it: the one whose place it covers half of (an element's own background), else the one holding the most of it (the experience bar, not the player bar's place over it), the element drawn before and then the best fit on a tie; else one whose last frame's box it's within 24 px of (a party list grown past its saved size); XIUI+'s own editor windows take none. Its mouse finds an element where it's drawn: the plugin's ScreenToClient answers through the moved boxes. XIUI+'s page in the HUD Manager has an Open XIUI+ Editor button, which closes the HUD Manager and runs /xiuiplus edit. In the HUD Manager an addon window's X, Y and Scale are on one line from its name's left, each value under its track and Scale without its reset (1.00x is its default), and rows no longer light up under the mouse (xiuiplus.cpp, plugin_move.cpp, fonts.cpp, d3d8.c, graphics.cpp, ashita and windower host.cpp, vana.lua, hud.lua, draw.lua, reference.md)
- True Font: the main menu's labels are drawn whole in mainmenu.font, as the Config windows' are: each label one text of VanaCore's own, where before the game's letters were kept and True Font's laid in their place one at a time, so the same letter came out a pixel different from one label to the next ("Bazaar" not quite like the rest, 2026-12-08). A label the game squeezes to fit its button ("Communication", "Alter Ego Points") is taken too while mainmenu.font.fixed is on (unset), drawn at the font's full size, its gaps of 2 units spaces; 0 leaves it to the letters laid one by one, narrowed as before. The labels drawn whole, the Config windows' too, now have their area's soft shadow (<area>.font.shadow), are drawn at their window's scale (<id>.scale, mainmenu.scale) about its point and sized for the layer ([ffxi] resolution.ui), and are cut where a window drawn after their own covers them, as the item lists' names are (labeltext.cpp, chatfont_whole.h, chatfont.cpp, textcache.hpp, listtext.cpp, vanacore.example.ini)
- Effects: the heat haze of a song on a whole party (Valor Minuet) no longer blazes with colour round the party some 1 to 2 seconds in (a player's report, 2026-12-08). Each screen-grab particle is drawn from the one copy of the scene with the game's own blend, dst = a * G' + (1 - a) * dst, in one draw; the two draws that added and took off a * (G' - B') summed over every haze on a pixel with nothing to hold it to one. [graphics] effects.grab documented (d3d8_grab.h, reference.md)
- Ashita plugins: XIUI+ works under VanaCore (issue 33). Its chat bar typed only the last letter: a plugin's key callbacks are now asked as the game's loop takes the key's message from the queue, before the game acts on it or TranslateMessage makes its character, as Ashita's keyboard hook asks them (plugins::take_key in input.cpp's PeekMessageA hook). IKeyboard::SetBlockInput and IMouse::SetBlockInput work, one switch each for every plugin, as in Ashita.dll: the keyboard's DirectInput reads empty (releases kept) and key presses' messages kept from the game, the mouse's messages kept after the callbacks; both let go when a plugin crashes. Ashita's offsets table (ashita.offsets.ini, [chat.inputtext] and the rest) is there from the start. The game's draw calls raise Direct3DDrawPrimitive and the other three (overlay.cpp; the first plugin to return true skips the draw), which XIUI+ reads the world's camera in for its bubbles and target rings. GetDeviceData callbacks get the read's flags then its room, in Ashita's order. A plugin's ScreenToClient, ClientToScreen and GetClientRect answer in the game's pixels, so XIUI+'s cursor and clicks line up in a window that isn't the game's size (window::plugin_pixels). While XIUI+ is loaded the game's chat logs are kept closed, so a new line no longer opens them over its chat. Get/SetWindowsKeyEnabled, Get/SetSilentBinds and Get/SetDisableGamepad set keyboard.windowskeyenabled, keyboard.silentbinds and gamepad.disable for the session (ashita core.cpp and host.cpp, plugins.cpp, input.cpp, window.cpp, overlay.cpp, binds.cpp, chat.cpp, gamepad.cpp, lua_api.cpp, windower host.cpp, reference.md, ashita-windower-compat.md, ffximain-offsets.md, addons 07-game-interface.md)
- VanaCore App: installing VanaCore or a bundled addon shows a bar sliding along (a marquee) instead of a full bar that seems stuck, from the download's end, its installer's signature check included, to the install's. The marquee is drawn again every 16 ms while it's up (ui.cpp Canvas::marquee, home_update.cpp, home_bundled.cpp, home.h kShareBusy, home.cpp's kMarqueeTimer)
- Hide UI: Balloon's balloon shows again with its Always on top on, in NPC talks and cutscenes (a player's report, 2026-12-08: it closed as soon as it opened). The Ashita port's Always on top draws it as an ImGui window, and its cinematic mode hides the game's interface 0.5 s into an event by writing the menu manager's hide mode (+0xB4) itself; every ImGui window went whenever that byte was 1, whoever set it. OnPhaseCtrl's three SetHideMode calls (the game's own key, Escape, a cutscene's reset) now go through VanaCore, which notes the mode as F11 does, and ImGui windows go with the interface only when the player hid it (hideui::hidden_by_player). An addon that writes the mode itself leaves them up, as Ashita does; fonts, primitives and labels still go with any hide (hideui.cpp, gui.cpp, reference.md)
- Targeting: Tab no longer freezes the game for good next to two characters on the same spot (issue 34). Tab past the last target walks back to the far end one target at a time (FUN_101579F0), each step strictly farther across the screen; the target it stands on is kept as a float while the others are measured at the x87 unit's precision, so above single precision (Direct3D 8's, which d3d8.c sets) two characters on one spot can each be farther than the other and the walk went back and forth between them for ever. The game's target checks running one after another for 250 ms in one frame now end it: no target till the next frame. The check is detoured for everyone, not only with drawdistance.target=game (distance.cpp endless_walk)

## 0.9.43

### Changed
- /vana: a page's icon in the list down the left has a space after it, as an addon's cube has; the bullet keeps its 10 (vana.lua M.hy.nav)
- /vana > Graphics > Toggles: the Mods page's switches are chips too: Rain, Wet ground, Wet characters, Lens drops, Weather, Settling snow, True Sky, Stone Relief, Sparkles, Zone lines, Zone name and Loading screen, each the same switch as its panel's. Stone Relief's chip stays off until its textures are downloaded, and says so (relief.lua M.relief_why, the folder looked at once a second at most); the Loading Screen's goes through its own switch (its addon and boot.txt line). Found in the Options tab's own rows, which merge_tabs now keeps by their old name (data.lua, relief.lua)
- Key binds: a symbol typed with Shift on US keys, as a bind's key name, is its key with Shift: ~ is Shift+` (a Windower init.txt's "bind ~ console", which Windower itself has no name for), ? Shift+/, ! Shift+1, and so on (binds.cpp, reference.md)
- Windower addons: coroutine.schedule(fn, seconds) returns the coroutine, as Windower's LuaCore does, not VanaCore's task table, so addons can hand it to coroutine.status ('suspended' while it waits: Skillchains, Balloon) and to coroutine.close, which takes it off the schedule and leaves its status as it was; fn may be a function or a coroutine of the addon's own, resumed in place (windower.lua, vana.lua, ashita-windower-compat.md, reference.md)
- /vana, the console and VanaCore's other windows: icons are centred by their ink, the middle of the glyph as drawn, not by their text box. The icon font's glyphs have 4 px of spacing after them and sit a little high in their line, so an icon was drawn 2 px left and high of the middle of its button (the close X in the corner of the box that takes its click); the gamepad tiles' hand nudges for it are gone (draw.lua M.ink and icon_centred, vanaui.cpp icon, vana.lua, gamepadtest.lua)
- Frame generation: VanaCore's weather particles (the snow, dust, leaves, embers, motes and ash of [graphics] weather) are drawn after the scene's effects while DLSS or FSR frame generation makes frames, held with the interface and laid over the upscaler's output, out of frame generation's hudless, so the made frames have them where the real frame does instead of moved with the ground behind them. weather_pass now only moves them on and lays the shelter map each scene; weather_draw draws them, flagged GfxDraw.fg_late (d3d8.c, d3d8_weather.h, gfx.h, gfx_d3d12.c, reference.md)

### Fixed
- /vana stats: VanaCore's world timed on its own, on the CPU and the GPU: True Sky, Mass Grass, Water, Rain, Weather, Settling snow, Snow Trails, Mass Birds, and the zone's floors and meshes drawn for the reflections and the sun's maps, each a line under VanaCore's world (under the game's scene on the GPU, the Direct3D calls on the CPU, Mass Grass with the squares of tufts it makes), and the composite's breakdown has the settling snow's coat. A tree button left of the close button folds the tree to its top rows (the frame, the GPU, the counters) and opens them again, with what was open under them as it was (gfx_work in gfx_dispatch.c round d3d8.c's scene end and sky.c's flush, gfx_d3d12_parts.h with the profile's names moved out of gfx_d3d12.c, gfx_d3d12_measure.h, stats.cpp, vanaui.cpp, reference.md)
- Discord: /vana > Client > VanaCore > Discord app picks the Discord application the profile shows as the game: VanaCore (VanaCore's own application, named "VanaCore - FFXI", with VanaCore's logo), CatsEyeXI, or Custom, a player's own application by its ID (Application ID, shown under it while Custom is picked: its digits, written on Enter or when the box is left; its art named "logo"). Kept as [discord] app and app.id. Without app it's VanaCore's for PlayOnline as installed (which had CatsEyeXI's application and logo till now, only named "VanaCore - FFXI"), else CatsEyeXI's; app=custom without an ID of 17 to 20 digits is the default. Another application picked clears the activity and connects to Discord again as it. /vana has a row of text typed in (kind 'text'), and vana.game.server() says retail. assets/discord_cover.png: the logo whole over the App's background at 16:9, for the Discord application's cover (discord.cpp, client.cpp, data.lua, vana.lua)
- Sun shadows: the sharp and middle maps take casters sunward as far as the far map's end, so with Range: Sharpness at Max a shadow no longer moves or changes shape as you walk back and forth, a lit square round your character where a tall caster sunward of its 200 units was clipped from its depth range (sun_fit's back, sun_cull; their still layers held to it: near_stale, still_stale's far end too). Softness is two rows, Softness: Environment (sun_soft) and Softness: Characters (sun_soft_movers, new: the shadows characters and anything else that moves cast, told apart by the maps' still layers, Direct3D 12), each Sharp 0, Low 0.025, Medium 0.08, High 0.16 (were 0.05, 0.1, 0.2). /vana Shadows: Sharp shadow range is Range: Sharpness, Middle shadow range Range: Sharp Blend, as five buttons; Shadow Quality under Distance; Underside Shadows in Advanced Settings; the buttons' padding 6 either side of each word, was 10 (gfx_d3d12.c, gfx_d3d11.c, gfx_sun_layers.h, gfx_d3d12_wet_hlsl.h, gfx_pom.h, graphics.cpp, data.lua, vana.lua, draw.lua, reference.md, d3d12-frame-order.html, vanacore.example.ini)
- Console: its kinds' pills (Errors, Warnings, Commands...) pick rather than toggle. With every kind shown, a click shows only that one; then a click on another adds it, on one shown takes it away, and taking away the last shows them all again (console.cpp, reference.md)
- Key binds window (/keybinds): while no bind takes screenshots, a Screenshot key button beside New bind binds Print Screen to /screenshot again. Where the start binds it so (VanaCore does, and Ashita's boot.txt SYSRQ line), it makes that bind now and takes scripts\keybinds.txt's lines for the key out, else it saves a /bind printscreen /screenshot line; Undo puts back what Print Screen ran before (keybinds.lua, reference.md)
- Windower plugins: the Nameplate plugin (Windower 3, 0x00040006) loads and runs. It calls the host's slots 0 and 3, which are Windower 4's settings block and console, slot for slot as Windower 4's PluginManager: left unknown, slot 0 took only `this` of its two arguments and Nameplate returned into its own block on the stack (an access violation in Load). Its settings file (plugins\settings\nameplate\defaults.ini), read and written through Windows' profile functions, is redirected with the plugins' other files (GetPrivateProfile*/WritePrivateProfile*, kernel32's and the api-ms-win-core-privateprofile sets). Nameplates: the Nameplate plugin is held off from the start, before scripts\boot.txt, when VanaCore will draw the names (True Font, or the shape or spacing fix), so a boot.txt line for it says why and doesn't load it, patching the game, only for the first frame to unload it; [graphics] nameplates* moved from graphics.cpp to graphics_names.h (legacy.cpp, abi.hpp, host.cpp, nameplates.cpp, nameplates.hpp, graphics.cpp, graphics_names.h, reference.md)

## 0.9.42

### Changed
- Camera: the mouse wheel zooms in every one of the game's mouse options (Config > Misc. 2: 0, 1 and 2), not just 0 and 2 (1d539e0). wheel_mode() answers true for any option once the game has its options, so the window procedure always hands the wheel to its reader (the menu under the pointer, else the camera) and both zooms read it (camera_wheelmode.h)

### Fixed
- VanaCore App: Settings > About > VanaCore version picks which VanaCore the App keeps installed: Auto (the newest), or any published release with an installer (0.9.10 on, from the Updates tab's list of GitHub's releases, now 100 long). A pick is kept as [app] vanacore.version in the App's vanacore.ini and its release's installer is run at once and at every start while the installed VanaCore isn't that version; the head says VERSION PICKED in place of UP TO DATE, and with the game running the App asks for it to be closed first. The App keeps its own two files when they're newer than the installer's, on Auto updates too. A zip install's drop-down is greyed out (home_update.cpp, home_settings.cpp, home_news.cpp, home_pages.cpp, home.cpp, README.md)

## 0.9.41

### Changed
- Camera: the mouse wheel zooms in the game's first mouse option (Config > Misc. 2, mode 0, which the keyboard size there also sets) as in its third (mode 2), with true zoom and the game's own zoom. The game checks the option ([[0x1062DACC]+0x44] == 2, FUN_1025C600) in two places on the wheel's way: the window procedure hands a WM_MOUSEWHEEL to the wheel's reader (the menu under the pointer, else the camera) only in mode 2, and to the mouse as a move otherwise (menus only), and the zoom reads the wheel only in mode 2. Both checks now call wheel_mode(), true for 0 and 2, and read_zoom asks the same; the option's other checks (which button walks, the left button's camera drag, the edge turn) stay the game's (camera_wheelmode.h)
- Sun shadows: Edge smoothing (sun_soft_zone) smooths only the zone's own shadows, never a character's or an effect's on Direct3D 12: on sloped ground under a low sun or moon it smeared a character's shadow half a unit each way, a blob past the legs (Selbina's beach at night). fx_blur tells a moving caster's shadow from the zone's by the sharp, middle or far map against the still layer it was made from: where the map is nearer the light than its layer, a mover cast it, and it's left sharp (gfx_sun_movers_hlsl.h movers, gfx_sun_layers.h blur_moving, sun_square). reference.md gains the sun_soft_zone row it lacked
- /vana debug: picking a view, a Shadow Layers part or a Normals view (or a rings Show/Hide button) always switches that pick on, taking out its [graphics.effects] <key>.enabled: a debug.enabled=0 left in vanacore.ini kept every debug view off whatever was picked, with no switch for it anywhere in /vana (debug.lua debug_pick)
- Window effects: [client] window.effects.speed (/vana > Game Options > Windows > Window effects speed, 1 to 25 times; the slider goes to 5) plays the game's own Window Effects faster, its Config option where a window's frame grows open before its contents show and shrinks as it closes: the length the game's Config setter writes (CatsEyeXI 0x1036A198, 25 ticks, about 0.4 s) kept shortened by it. With Window Effects off in the game's Config it changes nothing (windowfx.cpp)
- Free camera: /freecam turns with a drag of either mouse button, not only the right: the left drag that tilts the camera outside it did nothing once /freecam had the mouse. A release ends the turn once no button that started it is held (camera_flymouse.h, fly_look, fly_drag and fly_held moved out of camera.cpp)
- Windower: addons' keyboard event has the keys typed while the chat line is open, as Windower raises them (keyboard.blockbindsduringinput keeps them from Ashita addons only), a key a bind takes comes not blocked, as in Windower, and its flags have 8 Win, 16 Apps and 32 while the chat line is open: Trust's command list takes Ctrl + Up (36) as a Trust command is typed, and moves through its menus on the arrows it binds to block
- Sun shadows: the sharp map's fading edge into the one beyond it follows the player frame by frame on Direct3D 12: it went by the still layer the map is drawn through, which stays put while the map's cached casters are kept, so the hand-over jumped a unit or more at a time and shadows along it (a cliff's on Selbina's right) popped sharp and coarse as the player walked back and forth (gfx_d3d12.c sun_slice, u.smap3, smapn3, smapm3)
- Settling snow: Brightness (weather.snow.brightness, 0.5 to 1.5, 1 as made) sets how bright the settled snow is, never drawn darker than what it lies on, and Stone Relief pattern size (weather.snow.relief.scale, 0.25 to 4, 1 as made) how big the stretches of drifted stones and bare joints are on Stone Relief paving, larger the higher it goes (/vana > Mods > Weather; gfx_d3d12_snow_hlsl.h u.snowb)
- VanaCore App 0.1.10
- VanaCore App 0.1.9

### Fixed
- Sun shadows: the middle map is on by default again, out 60 units round the player (sun_mid; 0 since 2026-11-21), so a cliff a little way off has the middle map's 3 cm texels, not the far map's 7 to 15, with the sharp map kept at 10 for its centimetre ones. It's off from seven tenths of Reach (was nine), so the Medium preset's Reach 80 goes without its 128 MB. /vana > Graphics > Shadows: Sharp shadow range and Middle shadow range are out of Advanced Settings, under Distance, and pick Low, Medium, High or Max (sharp 10, 15, 20, 30; middle Off, 40, 50, 60, 80) in place of sliders: a sharp range under 10 did nothing on Direct3D 12, and a wide one spread its texels thin (data.lua, gfx_sun_mid.h)
- Sun shadows: doors and lifts cast again with the zone's own meshes (sun_zone_mesh, the default): the zone mesh leaves the map's door ('_') and lift ('@') pieces out, and the caster pass was off while it was held, so a shut door let the sunlight through (Neptune's Spire, Lower Jeuno, with the sun in line with the doorway). The pass now draws just those pieces within reach every walk, with the moving casters each frame, never kept and never in a still layer, so their shadows open, shut and ride with them (casters.cpp seek_movers, vanacore_gfx_seek_reach, GfxDraw.mover, Caster.mover, live_left_out)
- Camera: Stick slow-down time ([camera] stick.stop, 0 to 3 seconds; /vana > Options > Camera): once the controller's camera stick is let go, the camera goes on turning the way it was and slows smoothly to a stop; easing the stick back part way slows it the same way to the stick's new speed, and pushing it again takes over at once. 0 is the game's, a stop at once (camera_stick.h stick_glide)
- Graphics: a debug view /vana picks for the session isn't switched off by a [graphics.effects] <key>.enabled=0 in the settings file: a stray debug.enabled=0 left every debug view blank (graphics.cpp effect_enabled, ini::session_only)
- Rain and snow: a zone's drawn roofs are kept when its collision is read again mid-zone (Weather Effects or the rain switched on, the collision view, the ray-traced reflections), which dropped them till the next zone, and a cell of the shelter map inside a wall takes the roof beside it instead of the sky: the snow fell and lay in Lower Jeuno's halls, under its arcades and along their walls (d3d8_rain.h cover_fill)
- ImGui: a text size an addon gives with a font (AddText, GetFontBaked, CalcTextSizeA, CalcWordWrapPosition, RenderChar, RenderText) is held to 1 to 512 px, as ImGui::PushFont holds its own: partyfinder-vanacore 2.2.1's bell bounce (imgui.GetTime() less vana.time.clock()) asked a size in the hundreds of thousands every frame after a join request, filling the font atlas ("Out of texture memory") until the game crashed under Wine; the first one held is noted in the log (lua_imgui_methods.inc text_size)
- Camera: the game's own footprints (sand, snow, shallow water) are made again with the zoom out past 30 yalms: FFXiMain reads an actor's feet for them only within 30 yalms of the camera, which our zoom (distance.max over 30) took past; the reach is now measured from the point the camera looks at (camera.cpp reach_prints)
- VanaCore App: the server rail runs top to bottom again (darker, 68%), and the glass bar under the page is a panel floating like it, as wide, its corners rounded the same (Canvas::backdrop's glass_radius); an update's failed line sits inside the panel, the account and START moved up for it

## 0.9.40

### New
- HUD Manager: Windower addons' text and shapes in the Addon View and Addons > Layout (one "Text" window per addon, windower/<name>), moved and scaled like Ashita's fonts and primitives and kept in config\layout.json Windower addons' windower.text and windower.prim objects (vana.ui boxes) are added up per addon each frame and told to the layout as "Text and shapes##objects/windower/<name>", then drawn with its offset and scale. The addon's own positions are never changed: text:pos() and prim positions read what it set, and what it saves stays its own, the move on top. Its mouse events come in its own unmoved pixels (ui::to_own), so the texts library's hover and Shift + drag find its boxes where they're drawn.

### Changed
- VanaCore App: the settings gear is in the head beside the close X (a little bigger now), the glass bar runs the full width with the rail stopping on it, and Retail's Overview has PlayOnline's globe faint off its top right corner, cut to the page (assets/pol.png, res/pol.png)
- /vana: Client > Game split up. Its Display (renderer, mode, resolutions, frame rate, window, FPS counter) is Graphics > Display, the sub-tab Graphics opens at, with a monitor icon; Resizable window last under Anti-aliasing. Its switches are Game Options > Settings, with a cog under the HUD Manager. Keyboard hook thread and DEP at start are Client > VanaCore > Compatibility.
- Draw distance: an Objects slider ([graphics] drawdistance.objects) for how far trees, rocks and props are drawn, up to Scenery's; giant trees (trees.extend) left out where the camera can't see them; the occl settings documented
- LuaCore.dll: tested against Windower's own, call for call
- Windower: a LuaCore.dll of VanaCore's own, so an addon's own DLL finds Lua (#28)
- Launcher: retail's pol.exe made large address aware at Start Game (4 GB)
- Giant trees: cppcheck clean (the copy's floats through memcpy, Drawer's members initialized)
- Windower: get_mjob_data's blue magic from the first ask, by its slots
- Windower: get_position, get_map_data and get_item_augments, from the game's own code (#29)
- Windower addons: entering a Mog House is not a logout either
- Windower addons: a text in a font under 6 pixels or with a negative border, made only of spaces and full blocks, drawn as Windower draws it, as rectangles (Bars' bars and HP and TP marks, a green band across the screen before)
- Addons VanaCore has built in: timestamp held off while chat.timestamps is on; a once-a-session chat notice for addons and plugins whose job VanaCore does
- Windower addons: an addon's events are the ones it registers with windower.register_event (or a bare register_event), not another object's own (FindAll's texts tracker:register_event)
- Windower addons: string.gfind and math.mod, the Lua 5.1 names LuaJIT leaves out (Balloon: 'attempt to call field gfind')
- Screenshots: /screenshot hide keeps True Font's text, the game's own interface in another font
- Giant trees: the copy's matrix and corners written through memcpy, Drawer's members initialised (cppcheck)
- Sun disc: the sun drawn as a disc in the sky, with a haze, a horizon line and heat shimmer as it sets; off by default
- Retail: pol.exe marked large address aware at Start Game, so the game has 4 GB of memory in place of 2
- D3D12: Recompile shaders compiles them, not reads the same files back from the shader cache
- Window icon: VanaCore's from VanaCore.Core.dll itself, so retail's game window has it after PlayOnline
- Windower: get_mjob_data's blue magic from the first ask, by its slots
- Windower: get_position, get_map_data and get_item_augments, from the game's own code (#29)
- Windower binds and keyboard: Trust's menus (issue #26)
- Screenshots: a frame the 32-bit game has no memory for fails the shot instead of crashing the game

### Fixed
- Console (/console): a window of what addons and plugins say and the errors they raise, as Windower's console, colour coded by kind, filtered by addon or plugin, with a line to type commands in; GearSwap's errors in a user file are seen again
- Windower addons: text, shapes, the mouse and get_windower_settings in the game's pixels (its frame's, the back buffer's), as in Windower, scaled to VanaCore's interface and again when it changes; Chronicle's mouse no longer lands above where it drew (#28)
- Input: Disable left click character movement ([input] mouse.noleftwalk): a left drag over the world doesn't walk your character; the middle button's walk, in the game's third mouse mode, stays
- Windower addons: the load check stops after 0.25 s, and a name an addon only tests isn't reported missing
- Sun and its lens flare back in every zone: the game's 16x16 occlusion probes aren't held as grabs

### Misc
- Lint: two cppcheck findings over the baseline cleared: LuaCore.dll kept loaded on purpose (resourceLeak suppressed with the reason), Giant Trees' Tree members given initialisers

## 0.9.39

### New
- Chat line height: the chat line's row, the hold window's rows in the log and a new line's slide take the spacing

### Changed
- Chat log: how long a held line stays is a setting (chat.hold, the Hold time slider)
- Chat log: no gap under the last row while typing with the chat line moved (input.move)
- LockRect: no memory is E_OUTOFMEMORY, not D3D_OK with a null pointer
- Addons talking to each other: vana.addons.send and the addon_message, addon_loaded, addon_unloaded events (#25)
- Chat line height: the hold window's rows take the spacing too (chat.lineheight)
- True Font: the Chat Filters' "Hold" and "OFF" read as labels (menu2fon's letters)
- Windower: get_mob_by_id and get_mob_by_name look in C (Bars' 44 ms a frame in a busy town)
- PlayOnline: its desktop-wide mouse hook left out (retail.mouse)
- True Font: kanji in the menus' whole text keep their full width
- Background FPS: 30 by default (fps.background)

## 0.9.38

### Changed
- Chat timestamps: the wrapped lines' indent under the time taken out (chat.timestamps.indent)
- Title screen: snow over the title screen and the character select (title.snow)
- Giant trees: six-sided trunks to the sky with their branches, in-ground trunks too; off by default (trees.extend)
- Windower: SQLite is built in (Trust loads), and the chat line can be read and set
- Chat timestamps: the indent reads past the wrapper's 04 04 codes (chat.timestamps.indent)
- Plan: VanaSort and VanaFind (vana.sort and vana.find for addons)
- Giant trees: the trunk's band is cut from shader-drawn trees too (trees.extend)
- VanaCore App: Max FPS lists 120, 144, 165 and 240, as /vana does
- Windower: wc_match ignores case, as Windower's does (itemizer's "Unknown item")
- Windower: a plain coroutine.yield() carries on in the same frame (FindAll's delay)
- Giant trees go on up past where the zone cuts them off (trees.extend)
- Chat timestamps: wrapped lines can line up under their text (chat.timestamps.indent)
- True Font: the menus' and lists' text is whole text
- VanaCore App 0.1.8

### Fixed
- True Font: a list's rows scrolled above or below its window are cut by it again
- True Font: a list's letters outside their window's rectangle aren't cut by it (the title screen's terms)
- Login: a server key that isn't the login server's is a note, not a refusal

## 0.9.37

### New
- Windower: an added outgoing packet takes the buffer's own sequence number

### Changed
- Login: a server that takes only TLS 1.3 can be logged in to (Windows 11)
- True Font: the chat log's rows are whole text
- Hide your party's trusts (hide.owntrusts)
- Settling snow: Mass Grass lies low and white in it; patchy snow under trees

## 0.9.36

### Changed
- True Font: the party list's and the alliance lists' names and numbers are whole text
- /vana toggle <name> [on|off]: a Toggles chip from a bind or a macro
- Settling snow: a cloudy day's snow falls and lies outdoors only
- Discord: with several games open the Main is the one shown

## 0.9.35

### Changed
- Settling snow: snow falls wherever the snow lies
- Settling snow: snow found within 30 seconds of zoning in lies at once (was 10)
- Settling snow: DIAGNOSTIC log lines for why the snow comes, thaws or stays away
- Mass Birds: the name has a space
- /vana: the Mods tab's sections are in A-Z order
- MassBirds: Swarm chance is three buttons, Common, Normal and Rare
- Weather: Settling snow lies in the weathers ticked for it, and only in snow zones if asked
- Weather: Settling snow, with footprints and worn paths in it
- Al'Taieu: the dark pool under an Auroral Updraft drawn with the fog, whatever the draw order
- Height fog: the world's draws after the effects thicken below the camera only down to the fog's floor
- HUD Manager: Status Icons has no empty Timers heading
- Camera: Stick ramp-up time for the controller's camera stick
- Graphics: Characters shown at once (the game's 50-model limit) and a frame rate to hold in crowds
- True Font: a Japanese label's words laid in the whole label's box, so ユニティ情報 is its full size
- Addon packages: a .vcaddon installs Ashita and Windower plugins too
- MassBirds: flocks of the game's own gull cross the sky from time to time

## 0.9.34

### Changed
- Reflections: Reflect Effects draws the game's effects into its layer all at once (Eastern Adoulin's frame rate dip)
- VanaCore App: tells the game the profile it was started with and the install's version
- Windower: every windower.ffxi call checked field by field against LuaCore.dll, and the gaps closed

## 0.9.33

### Changed
- Windower: get_player() has target_locked
- Effects: a spell's heat haze is drawn from one copy of the scene (Valor Minuet's frame rate dip)
- Fog: the scene's ambient and fog are the pair most of its draws use, not the first draw's
- Reflections: the fake bump's four neighbour taps read the shadows' layer once, filtered
- Reflections: the ray traced layer's blur is two passes at the layer's size, not 81 taps a pixel in the lay-over
- Ashita plugins: a plain left click reaches their mouse callbacks (XIUI+'s windows and buttons)
- Discord: PlayOnline as installed shows as "VanaCore - FFXI"
- Windower: run(radian) runs along that heading (Silmaril's movement)

### Fixed
- Dark night: the game's Bump Mapping no longer leaves a zone's stone at full light

## 0.9.32

### Changed
- Login: the server key check is off unless [server] keycheck=1, and 2.1.1 is the version reported first

## 0.9.31

### New
- Windower addons: a packet an addon added goes out whatever another's handler returns

## 0.9.30

### Changed
- Free camera: /photo, and VanaCam's window where an install has it
- Shadows: Night time's rows apply with a placed sun or a held Time of Day too
- Player light: lit through the night whatever Night is; Darkness goes to 2
- Logs: a stats report opens Explorer only for the player; old logs deleted at start
- Stone Relief: a kerb stone on its own is left out
- Reflect Effects: trace the floors' rays at the effects' layer's size
- Multibox: each PlayOnline closes behind its own game

## 0.9.29

### Changed
- True Sky: only Ru'Aun Gardens is Sky, so Al'Taieu keeps its clouds overhead

## 0.9.28

### Changed
- Graphics: a float's finite test inline, not a call per shadow caster
- /fillmode alone switches between wireframe and solid
- Graphics: effects measured without a call per vertex, and only while the reflections mirror them
- True Sky: Hide upper clouds in Sky is on by default
- Addons: errors never unload a Windower addon, and are written without flooding the log or the chat log
- Windower: every bag has its 80 slots, before the game has sent them (GearSwap at login)
- Stats: the report's settings show each key's real default

## 0.9.27

### Changed
- True Sky: clouds below the camera in the Sky zones (#24)
- PlayOnline: polcore's own locks are each game's, not shared (multibox zone-in freeze)
- Stats: a timed recording's chat line reads "recording for X seconds. The final report will be saved to the logs folder."
- Reflections: Surface Depth in steps of 0.1, with finer low values
- VanaCore App: the Logs tab's header is just its buttons (no file count, no tooltip on Package Support Files)

### Fixed
- /vana: Fix Auto Run/Walk has a tooltip
- PlayOnline: credit Masikis for the multibox zone-in freeze fix

## 0.9.26

### Changed
- Windower: an input command keeps its trailing spaces (Shortcuts' mounts)

## 0.9.25

### Changed
- VanaCore App: Package Support Files on the Logs tab
- Lamp lights: shadows for the 16 characters the lights fall on most

### Fixed
- Sun rays: a plain bright sky no longer lays a blot over the skyline
- Camera: the zoom no longer writes over smooth timing's push-out (a crash)

## 0.9.24

### Changed
- Installer: an update leaves the desktop shortcut where the player put it
- VanaCore App: scroll bars can be dragged, thicker, and a 720 x 540 window
- FPS: above 60 the game keeps its normal speed, with TrueFPS's timing (#22)
- Frame pacing: steps aside for TrueFPS while it's loaded (#18)
- Windower: the 'party invite' event (#21)
- Stone Relief: a paving laid by the world on floor faces only, as an atlas's rectangle is: a .uv line for the whole texture laid a wall of the same texture in streaks straight down (Ru'Lude Gardens' brick walls under the stairs) (#16)
- Login: the current retail (Steam) client starts on a private server (#19)
- Windower: last_incoming keeps a packet an addon blocked (#23)
- Credits: Masikis for in-depth retail and Windower testing (#20)

## 0.9.23

### Changed
- Lighting: Indoor Light -0.5 by default, the lamps' light 2, its reach 20 and its shadows sharp
- Water: the game's own in La Theine Plateau and both Pashhow Marshlands
- Stone Relief: Reflection depth is 0.35 by default
- Freeze watch, and the process id on every log line
- Starlight Celebration: the decorations stand on the ground
- Input: a Windows key kept from Windows still reads as down to addons
- Aliases and scripts: several commands in a line, split by ;
- Stone Relief: Reflection depth
- Grass: grass is not cut away under a player who stands high up
- Lighting: Indoor Light one slider, real character shadows from the lamps
- Lighting: a Mog House is lit and shadowed by its own files

### Fixed
- Reflections: Windurst's dirt doesn't reflect

### Misc
- Lint: the indoor light's two new findings

## 0.9.22

### Changed
- Windower addons: a zone line is not a job change either
- Sound: sound.slots, and a watch over the loaded sound files
- Windower: get_bag_info's size is max, the name Windower gives it
- Grass: a Mog House has the city's zone id but not its ground
- Aliases: a trigger's slashes are not part of it
- Target window: the arrow over the target is not part of the window

## 0.9.21

### Changed
- Lighting: a lamp is a light the zone has, not a flame that was drawn
- PlayOnline: a second copy is stopped by its mutex, not its window
- Lighting: a spell's own glow is not taken for a lamp
- Lighting: the lamp and spell lights cast true soft shadows
- Launcher: the failure message boxes stay in front
- PlayOnline: several copies run side by side
- Windower: get_camera's aspect is the projection's, not the window's
- Lighting: characters cast shadows in a lamp's light
- Lighting: the Lamp Lights slider goes to 30
- Lighting: a spell light's shadow is stepped evenly instead of jittered
- Lighting: torches and lanterns light the world round them
- Input: the Windows keys are kept from Windows by DirectInput
- Windower: the rest of the API, from what its binary registers
- Lighting: a spell lights the world where it is cast
- Lighting: Dark interiors
- Windower addons: drop, lot, pass, widescan tracking, walk, the mob list and the camera
- Input: the Windows keys setting takes at once, with no restart
- Windower addons: a zone line is not a logout

### Misc
- Lint: the file-length baseline refreshed
- Docs: the Windower coverage tables regenerated

## 0.9.20

### Changed
- /vana: an addon's and a plugin's event rows keep their places
- /vana: the Normals view is the Debug window's, and never saved

## 0.9.19

### Changed
- Lighting: the Moon's Size and Brightness change the moon, not the sun
- Shadows: curved rock shaded by its smooth normals without shards
- /vana: a Time of Day bar under the header
- True Sky: slightly fewer high streaks
- /vana: Stone Relief's Textures a row with a state chip, in line with its banner
- Stone Relief: How deep slides smoothly, with finer low values
- True Sky: kept while an addon draws 3D as the scene begins (LibraPlates)
- Reflections: where a floor reflects comes from the zone's floors, not the picture
- Effects: the scene's camera from the zone when no character is in view
- True Sky: high streaks that curve and twirl, and a Cloud streaks slider
- Height fog: no sun glow from a sun behind the world
- Water: a surface over a bed of tiles is the water (Northern San d'Oria's moat)
- Reflections: off in Promyvion
- Draw distance: no far scenery past the lists from a list that holds none (Mount Zhayolm's tunnels)
- Scripts: lines in Windower's console form (jc war/nin, wait 2, input /x)

## 0.9.18

### Changed
- VanaCore App 0.1.7
- Addons: /vana is always on, and the key binds window can be switched off
- VanaCore App: installs VanaStore and keeps it up to date, and lists VanaCore's own addons first
- VanaCore App: the Updates tab shows the last four VanaCore and App releases

## 0.9.17

### Changed
- Stone Relief: reflections and shadows on its paving with the game's Bump Mapping on

## 0.9.16

### New
- Reflections' kept sky: a new zone starts with none, and what's kept follows the zone's fog

### Changed
- Reflections fade in over 10 seconds after a zone change

## 0.9.15

### Changed
- /vana stats <seconds>: a stats recording that stops by itself
- Stone Relief: its own normal maps, depth on by default and live (#15)
- VanaCore App 0.1.6
- Addon packets log: every packet an addon or plugin sends, under its name
- VanaCore App: a shorter welcome on Overview
- Direct3D 12: the rain's mask and the curved surfaces read behind a real branch
- VanaCore App: an Updates tab with the newest releases' notes
- True Sky clouds and water's sky copy, effects can be switched off from any renderer, fight watch for Absolute Virtue
- Login 2.2: PlayOnline's profile server through a relay, install checks and the region picked as xiloader does
- Retail: PlayOnline takes 20 accounts, goes straight to the game after login, and keeps its speed in the background
- Resizable window: on by default and under Resolution
- Fight watch removed: it took real screenshots at Al'Taieu zone-ins
- True Sky: VanaCore's own moving clouds in place of the sky pictures
- VanaCore App 0.1.5
- True Sky: sky pictures over VanaCore's sky ([graphics] sky=1, Direct3D 12, experimental), picked for the weather and the hour and crossfaded as they change
- [addons] boot= names the boot script in place of boot.txt (a file name under scripts\ ending .txt), so each of the VanaCore App's servers loads its own addons from the one addons folder
- VanaCore App: servers first. A rail down the left picks the server (Retail, then each private server, its icon or initials; + adds one; the gear is VanaCore's own Settings and Logs), and the tabs are that server's: Overview, Accounts (Retail: Profiles), Addons, Pivot, Graphics, Config
- VanaCore App: a Servers tab (Retail and private servers), and --loginversion for VanaCore.exe
- DLSS and FSR: Compare taken out
- Reflect Effects: no cover from effects that add light, nothing wide in the layer, a ray meets an effect only where it crosses it

### Fixed
- Windows key kept from Windows in any window mode, retail's hardware mouse on, Windower compat fixes
- GearSwap: job abilities and blue magic get their precast again
- Login: XI Loader's one-time passwords, menu, server key, hairpin fix and --diagnose
- Whitegate's gate floor: the sky's sheets don't end the world's scene, and the sun's glint goes whole into the maps' shadow

## 0.9.14

### Changed
- Notice banners: tighter text, lines 13 px apart (17 till now) and the title a line plus a 3 px margin above the text (16 px, 15 till now)
- Rain gloss: the sky's light never under a cool grey, so on a cloudy night (fog near black) walls and characters keep their gloss
- DLSS 5 on /vana where it can't run: the whole section locked with its switch shown off and a warning callout under the heading saying why (its rows stay in place, locked; none without Direct3D 12, where the DLSS panel's own bar says so); Graphics > DLSS > Logs: Open DLSS log (logs\dlss.log) and Open DLSS 5 log (DLSS 5's lines alone, out of the DLSS log and VanaCore's)
- Reflect Effects: leave out the sky's cloud domes and the zone's lit blended pieces
- Stone Relief: depth, kerbs and seamless paving from texture packs (#11)
- VanaCore App 0.1.4
- Rain gloss on walls and characters, camera zoom starts half way out, boot.follow, Windower addons get the login they missed
- VanaCore App: a Settings tab, FPS options and FFXI Config on Graphics, a welcome and Discord on FFXI, one button padding
- Characters: every character listed (Main, Alt 1..N), groups, and copies to any character
- Windower compat: windower.ffxi.move_item, stack_items and put_item
- VanaCore App 0.1.3
- VanaCore App: an Addons tab, From Ashita / From Windower bringing a player's addons, plugins and boot script over

### Fixed
- /freecam switches the freecam addon on when it isn't loaded: an install from before 0.8.276 has no boot.txt line for it, so the free camera came on without its window (Weather, Time, the sequencer). Loaded as /addon load does, so it's in boot.txt from then on
- VanaCore App: installs the latest VanaCore beside itself when VanaCore.exe isn't there, and 60 px taller

## 0.9.13

### Changed
- /vana > Effects: Brightness Bands under the colour grade's Advanced Settings
- Reflections: Hide Rain in Reflections (refl_no_rain, on by default)
- Reflections' effects traced through a layer of their own: no mirror, no floor levels
- Reflections' effects: mirror levels from level ground only, not a stair's ramp
- Reflections only on floors one can walk on (refl_walkable, on by default)
- Reflections: a stair caught by its collision's tilt from up too, not only from the picture's normal
- Ray-traced reflections: a character's reflection only where the screen's ray truly meets them
- Ray-traced reflections on stairs: no flicker over the steps, the railing's top or the effects
- Ray-traced reflections: a sky map, so the floor shows the sky above the picture too
- Ray-traced reflections: effects mirrored about two floor levels; the sky as the screen shows it
- VanaCore App 0.1.2

### Fixed
- Retail's 2026-11 client: the target read right again (YunaUI's target bar), and the gamepad's XInput check found in retail
- VanaCore App makes VanaCore's addon and plugin folders as it opens (addons\ashita, addons\windower, plugins\ashita, plugins\windower), each with its README, where they aren't there, as VanaCore does at start: the list and the writer are one header both build (src\core\folders_make.h; folders.cpp logs what it wrote)

### Misc
- tools\sigverify.py: what VanaCore reads from FFXiMain.dll checked to mean the same in other builds; tools\sigaudit.py committed

## 0.9.12

### New
- VanaCore App: VanaCore updated by itself as the app opens, where VanaCoreInstaller.exe put it (unins000.dat): the glass bar says Checking for updates in place of the profile and START, downloads a newer release's installer with a bar, checks its signature is this app's signer, runs it silently over the folder (the app's own exe and DLL moved aside to .old first, so it's never closed), then the profile and START come back with the new version. A green UP TO DATE pill beside the head's version when nothing's newer or it just updated; a failure gives START back with a red line. Only this install's own VanaCore in use holds it back. Tested on a retail install: 0.9.10 to 0.9.11

### Changed
- VanaCore App 0.1.1
- Ray-traced reflections from stairs and hills: the sky kept, effects on the floor in view, Whitegate textured
- /vana Reset: a panel's Reset leaves what each setting's own reset would
- VanaCore App: the HTTPS download and file checks shared (app\shared\net.cpp, net.h: WinHTTP, the system's proxy, TLS 1.2 and 1.3, WinTrust) by VanaCoreApp.exe's update of the DLL (exe\update.cpp) and the DLL's update of VanaCore from its home screen (dll\home_update.cpp). Not built or tested yet
- /vana: one layout, the one with the pages as tabs in a header. It was behind /vana3 and kept per person (layout = 'hybrid' in config\addons\vana\settings.lua), so players kept the old window, with the list of every page and the tools at the left, since 0.9.10. The old layout is gone: its title line, its list, its minimize and close; so are layout in settings.lua, /vana3 and /vana classic
- /vana Reset: an effect's strength back to its slider's default in the key's units (Reflections' Strength 5, not 10)

## 0.9.11

### Changed
- mcp 1.2: sym(name) and vcall(name, signature, ...): VanaCore.Core.dll's symbols from the .map beside the loaded DLL, refused unless the .map's timestamp is the loaded DLL's, at the base it's loaded at; C names with or without the leading _, C++ by a mangled name's start (one match only). An address carried over from another build called into some other function and took the game down
- Reflections: the bed under deep water takes none. floor_ok took the deep water's floor (kind 9, at its surface) over a river's drawn bed as collision hiding the floor, and the bed borrowed its neighbours' answer from a ring 8% of the screen across: from afar the ring reached the stone banks and the bed under East Sarutabaruta's river took their sky, milky water; zoomed in, none
- Water: a pond's flood stops at a fall. East Sarutabaruta's upper river flooded the river below its fall at its own height, 4-5 yalms over the game's water, and a 22,000-cell flood hung 8-13 yalms over the rivers north of it: the deep water's floor (terrain 9) counts only within FILL_SURFACE (1 yalm) under the level, a cell is made water from a neighbour only if its floor is no more than FILL_STEP (2.5) under the neighbour's, a flood's cell with a point over ground more than FILL_SHELF_DOWN (1.25) or another water's surface more than FILL_STEP under the level is none (the stair of water hanging beside the G-8 fall), shelves lie no deeper than FILL_SHELF_DOWN, and a flood's shelves reach FLOOD_SHELF (2) cells, not 8 (a bank's top a hand under the level chained water down it past the lip)
- /exec and /include: scripts in subfolders (/exec folder/script runs scripts\folder\script.txt), as Windower has them; each part checked, so no '..', drive or leading slash gets outside scripts\
- Ray-traced reflections: characters reflected from the feet up, not cut off at the knees
- Build Installer: AzureSignTool unquoted in Inno's sign command (pwsh passed the quotes to ISCC escaped: "Failed to execute Sign Tool command")

### Fixed
- Folders: addons\ashita, addons\windower, plugins\ashita and plugins\windower made at start if they aren't there, each with a README.txt saying what goes in it (written when the folder has none), so a new install shows where things go (folders.cpp; plugins.cpp no longer makes the plugin folders itself)
- Login: xiloader 3.0 (LandSandBoat from 2026-11-05), the lobby's data and view connections over TLS. VanaCore reports 3.0.0 first and, refused for another version it speaks (the server's message names it: "requires version 2.1.x"), logs in again once with that, the lobby plain: the version is checked before the password, so the refusal isn't a failed login. [server] loginversion= reports that version only. The data link is TLS end to end; the game's view connection goes to a relay on this machine (connect() redirected) that carries it to the server over TLS, as xiloader 3.0's does (loader_lobby.h). The launcher's Schannel client is shared (vanacore/tls.hpp: chunked writes, read what's there, no time limit after the handshake, the Windows 7 TLS 1.2 retry). The data link's packets are framed by their fixed sizes (5-byte requests, the 0x148 character list), as LandSandBoat writes them at 2.1 and since. GameLogin::lobby_tls, BootInfo 7

### Misc
- README: the Retail section's installer download is a button (assets/download_retail.png)

## 0.9.10

### New
- VanaCore App (app/): a C++ GUI in two signed files, VanaCoreApp.exe (the splash, the update check to come, then loads the DLL; changed rarely, as a new signed exe starts its reputation over) and VanaCoreApp.dll (the views and logic, updated freely), as the CatsEyeXI launcher's bootstrap and App.dll split. Its own solution (app/VanaCoreApp.sln, x86, the CRT linked in), a plain C interface between them with a version the exe checks (shared/app_api.h), each file's own version (shared/version.h), and the .vcaddon card's look (shared/ui.cpp). The first view: Play (VanaCore.exe --retail beside it) and Close
- /vana: Graphics pages tidied. Draw distance: the hide toggles sit with the distances, Fog is above the Advanced Settings box, no Distance or Hiding heading. Shadows: the day and night rows (Distance, Shadow Quality, Softness, Underside Shadows) at the top with no heading; Shadow Quality is Low, Medium, High, Max (512 to 4096; 8192 is an ini edit) and Softness is Sharp, Low, Medium, High (0, 0.05, 0.1, 0.2). Ambient occlusion, Reflections and Glow quality name their top level Max (Ultra gone: Max is the 24 taps, the 32-tap level is ini-only); AO's On characters is Characters Strength. Lighting: Ambient Light Strength, Sun Strength and Indoor Brightness are plain sliders at the top with no heading or switch (above 0 is on; M.unswitched switches on one an old <key>.enabled=0 left off), the two character light rows under them, and Temperature is Day/night warmth in Colour grade under Warmth. The Toggles page's chips for those follow the sliders (value off/on). The new layout's green headings have no reset arrow; Enable Advanced Graphics Settings is red. docs/reference.md and vanacore.example.ini follow
- Sound: 100 sound slots for everyone, and sound.max_sounds a cap changed while the game runs. The slots are made as the sound thread starts whatever the setting; max sounds stays what's asked for (the game's 12 or 20 as before, the slots past it unused) and soundslots::reload (overlay.cpp's settings reload) gives the game a new one at once: vana.config.set, or the file once taken up, logged as Sound: max sounds N. The max sounds check's forced 20 follows it, never under 20. Tested in game: 100 sounds at once; set to 20 live, 150 asked for over 30 frames peaked at 21; back to 100, 91. Docs: reference.md, ffximain-offsets.md (also kPosition, kStop), vanacore.example.ini

### Changed
- bundle_app.ps1: the App release in $appRelease, not $app: PowerShell's names ignore case, so $app was the [string] -App and the release became text (app.yaml prod: "has no VanaCoreApp-*.zip")
- /vana: the Client page opens at its VanaCore sub-tab at each game's start; the other pages still open at the sub-tab they were last on. vana 2.4
- HUD windows: [client] <id>.scale draws one of the game's windows bigger or smaller, 50 to 200 percent about its anchor point (the HUD Manager's Scale under Position; Party List and Main Menu so far, the menus the main menu opens in its place taking mainmenu.scale). The game lays the window out as ever: the renderer maps its screen-space draws by their viewport (d3d8_winscale.h, vanacore_gfx_window_scale, nested scales composed; ui_map_axis keeps the target's edge under a second mapping), and the mouse's tests of it are asked where the game laid it out (hudwin_scale.h: IsOnWindow's hook, IsOnButton through chat.cpp's on_button_hook); the HUD Manager's box is as big as the window is drawn. /vana: Frame rate's rows are above the window's place, and a section's sliders share a value column as wide as their widest value, so the tracks end together. In the docs and example ini
- Reflections: wetness is a look of its own: wet ground darker with its colour deeper and the reflection sharp from above, dry ground softer (more blur, ray-traced blur raised as refl_wet goes under half) and reflecting at low angles. With the ray-traced reflections' blur on, the floor's grooves are taken off after the blur (refl_relief), so Surface Depth still shows. The tree's ray keeps the first of two surfaces at one place (a triangle stored twice), which traded places ray to ray and flickered; the screen's nearer hit is shown only where the tree has no surface at that point. Render visual 33 shows what the tree's walk met (magenta out of steps, blue the sky). In the docs and example ini
- Screenshots without the interface: the MCP screenshot tool's ui false gives the 3D scene alone as the frame shows it (effects, upscaler, colour grade), copied just before the game draws its interface (gfx_scene_shot.h, d3d12 and d3d11). Water's triangles debug view ([graphics.effects] debug=34, d3d8_water_tris.h): each triangle a flat colour, its edges in black over it; on /vana's Debug view. Ray-traced reflections: the game's effects mirrored about a level raised by refl_rt_fx_level, a batch's pieces each a caster of its own, the ambient light and the sky's colour on what a ray finds. mo_draw's screen-fill tests moved to gfx_d3d12_mo_fill.h for gfx_d3d12.c's length; in the docs and example ini
- actorscale: a VanaCore addon that makes the target bigger or smaller, on your screen only (/scale: a window with a size slider; /scale <0.1-10>, up, down, reset, resetall, list)
- The log window's Maximum lines displayed (Config > Windows > Window Settings) goes down to 1, not 4 (game_config.cpp): option 15's least in its table, the Window Settings' Left key and the log window's own setter, which took anything under 4 as 24; in the docs
- Chat log: the expanded log's line selector in chat.lineheight's rows (chat_lineheight.h apply_selector): drawn and picked by the mouse by L pixels, not 16, and its box L tall from L - 1 over the row's bottom. With 20 px rows it stepped 16, fell between lines a few rows up and sat 5 px low, clipping the line's top
- A welcome line in the chat log once per game start, when the character is first in: [VanaCore] Thank you for using VanaCore! Type /vana in chat to get started (/vana in yellow)
- Ray-traced reflections on by default (refl_rt 2), worked out at a share of the scene's size (refl_rt_res, 0.5 by default; /vana Low to Max) with an optional Gaussian blur (refl_rt_blur) and the game's effects mirrored into them (refl_rt_fx), the tracing's shader and effects in gfx_d3d12_rt_hlsl.h and gfx_d3d12_rtfx.h. VanaCore's weathers other than rain (d3d8_weather.h, graphics_weather.h): embers, dust, leaves and wind, snow, motes of light and ash round the camera in the server's weather where the zone's files have it, none under shelter (weather, weather.fire/dust/wind/snow/light/dark, weather.preview for the session); on /vana and in the example ini and docs
- Chat log resized by chat.lineheight's rows (chat::line_height), not the game's 16 units: with 20 px rows a resized log kept 4 rows too few and left a gap over its first line
- Water: the whole sea (water.sea's plane over a zone whose water reaches its rim) drawn as a 24 x 24 grid (SEA_GRID), its cells finest round the camera, in place of one quad out to the reach (50,000 yalms with water.horizon): clipped to the view, that quad gave the pixels near the camera a surface place and depth a few centimetres off that moved with the camera, and in Bastok Markets' canal the shore's teal fade and foam rim came and went along the whole bank with every step
- Ray-traced reflections on /vana (Graphics > Reflections > Method: Screen Space or Ray Tracing, refl_rt 0 or 2; docs), the zone's own meshes traced with their textures and vertex colours. A True Font area's shadow switch is its own (only the buttons' chain, titles, main menu and Action Menu, shares one). gfx_d3d12.c and graphics.cpp over the filelen lint and gfx_scene_done over lizard's allowance (370 of 365) until they're split
- VanaCoreApp: Graphics has Mode, Resolution and UI resolution drop-downs as /vana lists them ([ffxi] mode, resolution.game, resolution.ui; a resolution pick takes out [window] lastsize), the scene effects switch and the renderers' notes gone. Profiles before Pivot; a Logs tab (every .txt and .csv under logs\ and chatlogs\, newest first, opened in Notepad); each profile a desktop shortcut "FFXI <name>" (VanaCore.exe --retail --ini, VanaCore's icon); the App's own tooltips on its icon buttons
- Ray-traced reflections, work in progress: a zone's blended parts and movers go into the zone mesh for the reflections alone (rt_only, their own buckets; blended parts as cut-outs by their texture's alpha, movers where they stand at the start), kept out of the sun's shadows. graphics.cpp and gfx_d3d12.c are still over the filelen lint's allowance (2492 of 2486, 17558 of 17454) until they're split
- Ray-traced reflections, work in progress (refl_rt): a bounding-volume tree of the zone's triangles (rtbvh.c) built from the zone mesh and walked in the pixel shader (the game is 32-bit: no DXR), the D3D12 side in gfx_d3d12_rt.h; with the zone mesh, floors and casters' changes it needs. graphics.cpp and gfx_d3d12.c are over the filelen lint's allowance (2492 of 2486, 17551 of 17454) until it's split
- True Font shadow on /vana: each area's Shadow on one line under its font line (a switch, Opacity a bar, Blur and Thickness drop-downs, what's drawn unset shown from the area it follows); blur up to 10, thickness up to 5, the shadow straight under the letters by default (x, y 0). Chat line height ([client] chat.lineheight, chat_lineheight.h: the chat draw's four row steps patched). Shadows' Time of day on /vana (freecam's daytime), freecam's panel on the shared tab bar
- VanaCoreApp: the home on the background picture (assets\appbg.png) under a dark tint, a frosted glass bar at the bottom with the status on the left (icon, title, detail, a bar for downloads) and START on the right: a drawn button, a drop shadow, a 1 px cyan border, blue left to right, PT Serif Bold (res\ptserif_bold.ttf, OFL) a pixel spaced over a dark shadow, white to a cool grey. Icons from Material Symbols Outlined (res\symbols.ttf, cut by res\make_symbols.py), loaded from memory. The head reads "v<VanaCore's version>  -  by: Vekien & Carver": VanaCore.Core.dll now carries a VERSIONINFO (ProductVersion from version.hpp's VANACORE_VERSION_TEXT, which release.yaml sets with kVersion)
- True Font shadow: a thickness (<area>.font.shadow.thickness, the shadow's letters fatter), the area's outline kept over it, down follows across until .shadow.y is set; the main menu's font line and its shadow in one box on /vana (box_span). The shadow's code into chatfont_shadow.h (chatfont.cpp back under the 1500 lines filelen allows). Ambient occlusion and reflections on /vana in 1 to 10 steps (Thickness, Character Smoothing and Sun Glint Off/Low/High, the reflections' reach under an advanced group); ao_chars 1.0, ao_soft_chars 0.5 and refl_dist 100 by default; Smoothing over frames off the panel and every file's temporal put back to 0.99 once (registry.cpp reset step 4)
- Water: the zone's floors and the sea's state (g_wfloor, g_sea, SEA_*) into d3d8_water_level.h, with the code that keeps them: d3d8_water.h under the 1500 lines filelen allows (1528 on main)
- VanaCoreApp: the splash checks GitHub for a newer App release and swaps in its DLL (SHA-256, signature, version checked; the old DLL kept to roll back); app.json carries the DLL's hash
- /vana window: green switches, a hide-the-list button at the bottom left, Debug window's tab bar sized to its tabs
- True Font: a soft shadow under the letters (<area>.font.shadow, blur, offset, opacity) in the outline's place; /vana rows for it
- AO rings removed (ao_rings, ao_ring_spacing): in a GPU-bound A/B they saved 0.66 ms a frame (3.6%), nothing at all when CPU-bound; ao_quality already sets the taps. Shadow, rain and grass rings stay
- Ambient occlusion rings cut harder: past each ring 60%, 40% and 25% of the taps (was 75%, 50%, 30%), and the floor for the blur's block a quarter of what it was (0.05 per pixel of the taps' disc), so the rings take effect from a disc of ~9 pixels out rather than doing nothing inside ~100 to 200 world units. Ring spacing 2 to 150 (was 5 to 60)
- /vana search: a row is found by its name only, not by its tooltip or its section's title (a font or colours row by its parts' names too)
- Launcher: --gui taken out (the start screen becomes a retail start app of its own; its last version is the commit before this)
- Launcher: --gui start screen drawn as the .vcaddon card (the /vana palette, VanaCore's logo, round corners, its own text boxes), and its console let go while it's up (Windows Terminal ignores ShowWindow). Kept here for the retail start app's own repo; taken out next
- Launcher: --gui without --ini reads vanacore.ini beside VanaCore.exe (its path had "\v", a vertical tab, for the backslash)
- Launcher: --gui start screen (work in progress): Retail / Private server, the server and a settings file picked before the game starts, handed on as --retail, --server and --ini (gui.cpp, gui.hpp)
- /vana: hybrid layout work in progress, and the Loading Screen and Zones pages named under Mods (loadscreen.lua, zonename.lua, reference.md, vanacore.example.ini: /vana > Mods > Loading Screen, Mods > Zones)
- /vana: hybrid layout work in progress (/vana3): a section drawn as panels (M.hy: card, begin, span, open, close, row, finish), a line across under a panel's heading and a faint line between its rows, flat by default (M.hy.FLAT, no box). /vana dlss and /vana fsr open Graphics at DLSS / FSR, and a sub-tab's name alone (/vana windows, /vana shadows) opens its page at it
- /vana: HUD Settings and HUD Presets are windows of the HUD Manager (gear and pen icons, resizable), the HUD page leaves the list of pages and Game Options' list opens the HUD Manager from its first entry. Preset names are cyan with a green tick on the loaded one, Bundled presets load from their names, Disable True Font in its own box before Default Font, Addon View icon green when on
- Debug window: no /vana debug label in the title bar

### Fixed
- /vana: the Experimental page is gone. Water Shader is the Mods page's (after Weather Effects, "(Experimental)" off its name, its banner in place), Normal maps are Graphics' own as Normals (WIP), after Depth of Field, and the Layers list names them so too. The Graphics page's search takes glow, elight, reflections, refl, normalmap and normals; the Mods page's water. A Graphics preset, /vana preset and the Copy Graphics Settings tip no longer speak of Experimental settings. vana 2.3
- /vana tidy, height fog keys and defaults, Texture Filtering's mode, weather looks and wind, Bounce Lighting off at night, fight watch, HUD scales. /vana: a warning banner heads every Advanced Settings box, the banner standard lives in draw.lua (M.banner, M.banner_height, M.wrap_lines, spacing in M.BANNER; text lines 17 px apart), Weather Effects and Snow Trails are the Mods page's with an Experimental banner in place of "(Experimental)" in their names, panels named in title case (Ambient Occlusion, Bounce Lighting, Height Fog, God Rays, Texture Filtering, Ink Lines), Character brightness without its x, Bounce Lighting's Quality is Detail (Soft to Sharp). Height Fog: Density and Thinning 0 to 100, Thickness under Density, Distance from Camera, Thickening stops below under Advanced Settings; defaults Density 0.01, Thickness 0.6, Glow Towards Sun low; fog_sun is fog_sunlight (0 to 10, as /vana shows it) and fog_g fog_glow (low, medium, high or a number), an old key moved on start (registry.cpp move_old_keys, times 5 for the sunlight) and in a preset as it's read (vana.lua M.old_preset_keys). Texture Filtering: Filtering (aniso: 0 the game's, 1 trilinear, 2 to 16 anisotropic) laid over whatever filter the game asks for, down a chain as far as it was filled, and Texture Sharpness (tex_sharp, up to 2 mip levels finer), both in gfx.h gfx_world_filter for both renderers; neither reaches the ground yet, and a temporary probe logs which check it fails (not built). Weather: Weather preview shows the game's own sky, fog and light for the picked weather (weatherpreview.lua), a weather the zone has no look for borrows another zone's (weatherlook.cpp, d3d8_weather_look.h), and the particles' wind has Fixed direction, Direction, Drift and Strength. Bounce Lighting: Off at Night fades it out 17:00-18:00 and in 05:30-06:30 outdoors (gfx_d3d12_gi_clock.h). Fight watch near an Aern logs the frame's lighting for the Al'Taieu white-out reports (fightwatch.cpp, d3d8_fightwatch.h). HUD scales for the cast bar and target window (hudwin_scale.h). In the docs and example ini
- Reflections: the ray-traced reflections' tree is split by the surface area heuristic (rtbvh.c: 16 slices an axis; the median where it finds no split, or where a leaf could pass 28 deep, the shader's walk keeping 30 nodes by) and the walk no longer reads and tests a node twice: the rays took about 10 ms at Bastok's Metalworks gate and take about 4. Surface Depth works with Ray Tracing as with Screen Space (the ray is bent by the floor's relief), is 0 to 20 in /vana for 0 to 2.0, and fades in from the player's feet over refl_bump_near (Surface Depth Fade). What moves (a door, a lift) is marked in the tree and the screen's picture of it stands over the tree's; a surface under cover that the sun doesn't reach (an arch, a recess) takes half the light, by a short ray up. The floor mask's narrow tops are found along the floor's own plane, so the mask no longer goes black as the camera pitches. Ray Tracing's rows are under a heading of their own in /vana. Defaults: Quality High, Roughness 5, Surface Depth 2 fading in over 30 yalms, Sun Glint High, Ray Tracing Resolution High with the effects reflected, Reflective Distance 150, no lift. In the docs and example ini
- VanaCore's installer is Inno Setup's (installer/vanacore.iss) and VanaCoreApp's own installer is gone (install.cpp). The setup is dark, on the App's backdrop with VanaCore's logo, titled "Install VanaCore by Vekien & Carver", each page headed with VanaCore's name and version; it suggests VanaCore beside FINAL FANTASY XI (the registry's install, one folder up) when the player can write there, else their own Programs folder, and turns down a folder they can't write to (Program Files). Build Installer (.github/workflows/installer.yaml) makes it from a release's zip, signed with the setup's uninstaller, onto that release as VanaCoreInstaller.exe: after release.yaml's draft, again after promote.yaml publishes it, or by hand
- Reflections: how wet the ground looks goes with the strength (refl: low a soft sheen at low angles, high a dark sharp mirror); refl_wet is read and no longer used, and Wetness is off /vana. The reflections' mask is a debug view of its own (14, Reflection mask), the narrow tops of things kept out of it; the mirrored effects' level is raised by the blur's radius too
- Water: the whole sea's mesh is a geometry clipmap (d3d8_water_sea.h sea_clipmap): even 2-yalm cells round the camera, 16 a side, then levels of cells twice the size, each with the finer level's square cut out and held to the world on its own grid so the triangles don't slide as the camera moves; each cell four triangles to its middle, the coarser cells along a finer square split at their sides' middles to meet its corners (no T joins). It was a 24 x 24 grid in cells by the cube of the step from the camera: a few cells 30 to 1,000 yalms across in view, long slivers to one point under the camera
- VanaCoreApp as VanaCore's installer (app/dll/install.cpp): run from a folder without VanaCore.exe, it asks where to put VanaCore, takes the newest release's zip from GitHub, unpacks it there with VanaCoreApp beside it, makes the shortcuts and an Apps & features entry, then opens the App; --uninstall takes it away again. installer/vanacore.iss: an Inno Setup 6 script for one setup exe with the whole package in it
- VanaCoreApp: tabs under the logo and profiles. FFXI (the install from the registry with a tick, else Locate: [app] ffxi and each profile's [client] retail.pol; VanaCore beside the app; Gamepad Config, the game's folder), Graphics ([graphics] renderer, effects), Pivot ([pivot] enabled and rootfolder, [pivot.order] on/off and up/down), Profiles (a named settings file each, vanacore.profile-<n>.ini copied from the one in use, VanaCore.exe --ini; vanacore.ini's [app.profiles] and [app] profile; renamed in place, deleted to the Recycle Bin) and About; Errors, red with its count, only when something's wrong and opened by itself, each with what fixes it. The footer: the profile (its pick-list above it) and START side by side in the middle. The tab panel darker with a soft inset shadow, the background 5% past covering the card (its border lines cut off); icons for them in symbols.ttf
- Water: a sea drawn twice, one sheet over the other, is the upper one's: Port Jeuno's under-sheet no longer the sea's level
- Target window: a name too long for the window goes onto two lines again with its True Font on, as the game has it (after its ':', else at the last space the first line fits by, the second 12 lower), where it was always one line and ran past a short window's edge. target.name.oneline (/vana > Target > Name > Name on one line) keeps it on one line, True Font or not. Tested in game. vanacore.example.ini: target.name.oneline
- Macro bar: Esc leaves a moved Button Edit box again. With macroeditoptions.move on, the box (Copy, Paste, Delete) was left on layer 5 so it's drawn over the macro bar; the layer (window +0x60) also orders the menu manager's list (0x1015C840 keeps 5 or more ahead of the rest), and each frame the manager gives the keys to the first window of it that can take them (0x1015E9B7). Esc handed the keys to the row, the row went in behind the box, and the next frame the box had them back: the menu couldn't be left without a relog. The layer is now the window's only while the manager draws its windows (hudwin_place.h: kDrawAll, 0x1015E3D0 detoured, raise before, lower after), for the item details too (itemdetails.move). Reported by Draugr; tested in game. docs/ffximain-offsets.md: the new pattern
- Sound: a sound that couldn't start no longer moves or fades out every sound. With max sounds reached the game hands a sound the handle -1, which the sound thread takes as every sound playing; a world sound's position (FUN_10038250, command 3) and stop (FUN_100369F0, command 5) send their kept handle checking it only for 0, so one that never started moved, quieted or faded out all of them (sounds cutting out on an AoE weaponskill on a pack). They send 0, no sound, for it instead. Whatever sound.max_sounds is, hooked as the sound thread starts (soundslots.cpp). Found by Settra. docs/reference.md: Sound slots

### Misc
- README: a Retail section (in active testing) with the latest installer's download (VanaCoreInstaller.exe on the latest release)
- Lint: back under the baseline. graphics.cpp's apply_grass is an include unit of its own (graphics_grass.h), draw_packet's half-pixel check is uncentre_half_pixels, and the zone DAT's section walk is one (zoneweather.cpp walk_sections, a Section each), which read_weathers and weatherlook.cpp's read_zone both take. cppcheck: members given initializers (registry.cpp's Value, Named, Move, StandInValue and Reset, hudwin_scale.h's Extra, targetwin_name.h's NameFrame), consts where nothing writes, the screenshot callback's vector and string by reference, the comma statements split, casts to float through void*, the RT up vector's local renamed and copied in, the backdrop strength's NaN case said as such, and the fight watch's draw-log hook only in VanaCore's build (its stub always said no)
- Release: VanaCore App released on its own (app.yaml: dev builds, signs, pushes VanaCoreApp.exe and .dll to vcdev and drafts an app-v<version> release; prod puts the tested draft's files into the vanacore build and the latest VanaCore release's zip, then publishes it, never marked latest). The exe is the last published App's while VCAPP_EXE_VERSION is unchanged. VanaCore carries the newest published App: release.yaml bundles it into every package, promote.yaml again after promoting (bundle_app.ps1). push_build.py --partial pushes a few files into a build without listing or deleting the rest
- docs/reference.md: Sound slots, what sound.max_sounds above 20 changes (the 26 walks VanaCore rewrites, the cache check before a loaded sound is freed among them; the status list kept at 20), and what more slots don't change: sound groups stopping each other, the 0x20 once-at-a-time bit, the 22 loaded sound files, voice stealing. World Sounds Volume covers the weather and the zones' and events' ambient loops (in soundmix.cpp since f2e4f0d), weather changing at once as it moves
- docs/ffximain-offsets.md: every place VanaCore hooks, patches or reads in FFXiMain.dll, feature by feature (132 sections, about 390 patterns): its setting, what it changes, each pattern with its source line, what's read back from the match, the CatsEyeXI addresses the source records, and how it copes with retail. Above the catalogue: how a signature becomes a hook (scan::find, scan::operand, detours, call rewrites, byte patches), what keeps the patterns working in retail (wildcards, read-back, alternatives, sigs::item_data_shift), and a watch list of what the audit can't see: the gamepad's fixed addresses in input.cpp, operands read past a pattern's end, fixed distances (kTargetPointer 0x2F4), structure fields written into patterns, and the patterns added since the 2026-10-31 audit. Linked from retail-signatures.md and reference.md

## 0.9.9

### New
- **Snow Trails:** A new snow.sand setting (off by default) lets sand ground take footprints too, from the next zone.

### Changed
- **/vana:** Advanced Settings groups now show when Enable Advanced Graphics Settings is on, DLSS 5 has a heading of its own, and only the panels' Reset buttons remain.

### Fixed
- **Water:** The far sea now fogs to the sky over the horizon instead of the zone's flat grey, and a tree on the shore no longer leaves its crown in navy on the sea.
- **Name icons:** Name icons now stay clear of the name on ultrawide screens.
- **/vana:** Banners no longer tint their row under the mouse.

## 0.9.8

### New
- **Water:** VanaCore's water now mirrors the world around it, the shore, trees, walls, cliffs and characters, broken up by the waves, with the sky's own clouds and dusk colours in it (by Carver).
- **Water:** Rain now leaves spreading rings where it lands on VanaCore's water, none under roofs or bridges (by Carver).

### Fixed
- **Water:** Lake Mechieume should now be VanaCore's water from shore to shore, without a jagged line across it, and Jugner Forest's and East Sarutabaruta's rivers should run on unbroken (by Carver).
- **Water:** Fountains should no longer show bands of water by the screen's right edge with a large Background resolution, as in Bastok Markets (by Carver).

## 0.9.7

### New
- **Mass Grass:** A new Mega dense option under Coverage fills all the ground the game calls grass, not only its green spots, for thicker grass in places like Konschtat Highlands.
- **Shadows:** A new Sharp shadow fade setting under Advanced Settings sets how gradually the sharp shadows near you blend into the softer ones farther out.

### Changed
- **Shadows:** Sharp shadow range is back to 10 by default, and thin shadows past it should now soften gradually as you walk instead of popping in and out.
- **Mass Grass:** Dry grass now only grows outdoors.

### Fixed
- **Mass Grass:** Grass should no longer grow on the floor of the Windurst Mog House.

## 0.9.6

### New
- **Ink Lines:** Mass Grass can now have its own ink lines, with their own darkness, width, edge sensitivity and fade, under Ink lines > Grass (Grass darkness starts at Off).
- **/vana:** Every panel has a Reset button on its heading (click it twice) that puts everything in the panel back to its default, switches included.

### Changed
- **Addons:** VanaStore now loads on its own at start, like /vana, and stays off once you switch it off.

### Fixed
- **Shadows:** Shadows on snow and other rounded ground should no longer be cut off or vanish as the camera moves under a low sun, such as at dawn and dusk in Qufim Island, Xarcabard, the Dunes, Sarutabaruta and Windurst Woods.
- **/vana:** Resetting a panel should no longer leave switches such as Blend with the game's shading or Dry grass on, and Mass Grass's reset should now also clear its old hidden settings, such as the old tuft limit that thinned the grass.

## 0.9.5

### New
- **Mass Grass:** Grass now grows shorter toward where it ends and as it climbs toward its steepest slope, instead of stopping at full height in a line (along La Theine Plateau's hills, for one).
- **Mass Grass:** Grass wholly outside the camera's view is now skipped.
- **Mass Grass:** An eye on each Grass Library row shows that plant alone.
- **Addons:** Addons can now tell which server the game is on.

### Changed
- **Mass Grass:** How much grass is drawn now follows Range and Quantity alone.
- **Mass Grass:** Grass is now lit by its ground's slope as the game lights it, so it should match the ground through dawn, dusk and night.
- **Mass Grass:** Some zones now have their own path padding (none in Wajaom Woodlands), and the slider is locked there.
- **Mass Grass:** New defaults: 150 yalm range, full quantity, shorter grass, no flowers and dry grass off.
- **Water:** VanaCore's water is now off in 87 zones with no water of their own, such as the Promyvions, Castle Zvahl, Crawlers' Nest, Xarcabard and the battlefields.
- **/vana:** The Mass Grass panel is reworked: Range in tens of yalms, Quantity and Height as percents, and an Advanced Settings group.

### Fixed
- **Shadows:** La Theine Plateau's hills should no longer have dark squares down their slopes under a high sun.
- **Shadows:** Mass Grass should no longer look grey all over with shadows on and ambient occlusion off.
- **Shadows:** Shadows under and on trees should no longer flicker with Shadows from things off screen turned off (Wajaom Woodlands).
- **Water:** The water's glint should no longer come and go as the camera moves where the walls are unlit (Lower Jeuno).
- **Sliders:** With flat sliders on, the party list's HP, MP and TP bars should no longer be drawn as sliders.

## 0.9.4

### Changed
- **Water:** VanaCore's water is now also off in the Sea of Al'Taieu's zones (Al'Taieu, the Grand Palace of Hu'Xzoi, the Garden of Ru'Hmet and Empyreal Paradox), leaving the game's own water there.

### Fixed
- **Tooltips:** The chat logs should no longer drop down under an item's details when they're taller than 12 rows.

## 0.9.3

### Changed
- **/vana:** Client's About and VanaCore tabs are now one, Client > VanaCore, with the banner and the version at the top.
- **Water:** VanaCore's water is off in Alzadaal Undersea Ruins, leaving the game's own water there.

### Fixed
- **Rain:** Rain should no longer fall in indoor zones such as Monastic Cavern, Qulun Dome, the Boyahda Tree and the Temple of Uggalepih.
- **Mass Grass:** Beadeaux and Beadeaux [S] should have grass again.

## 0.9.1

### Changed
- **Rain:** VanaCore's rain now falls only in zones that have rain of their own, in the server's rain as in thunder.

### Fixed
- **Rain:** Phomiuna Aqueducts should no longer have rain indoors.
- **Water:** Selbina's ferry's lower deck should no longer be drawn as water, or leave patches of water behind as it sails.

### Misc
- **Source:** VanaCore's source is now on GitHub.
