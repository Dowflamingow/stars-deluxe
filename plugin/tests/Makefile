# Host tests for the pure parts of the plugin. Needs a PC C++17 compiler:
#   make -C tests            (MSYS2 / WSL / Linux g++)
#   make -C tests CXX=clang++
# MSVC: cl /std:c++17 /EHsc /I ..\Includes settings_test.cpp ..\Sources\Settings.cpp ..\Sources\SettingsFile.cpp
# sigscan_test.py needs Python 3.9+ (Windows: PYTHON="py -3"); pass
# CODE_BIN=<Ultra Sun v1.2 code.bin> to also run the real and shifted-copy checks.
CXX      ?= g++
CXXFLAGS := -std=c++17 -Wall -Wextra -Werror -I ../Includes
ifeq ($(OS),Windows_NT)
CXXFLAGS += -D_CRT_SECURE_NO_WARNINGS
endif
OUT      := build
PYTHON   ?= python3
CODE_BIN ?=

TESTS    := $(OUT)/record_test $(OUT)/photo_mode_test $(OUT)/quick_save_test $(OUT)/image_test $(OUT)/hires_test $(OUT)/band_column_test $(OUT)/layer_runs_test $(OUT)/pillarbox_test $(OUT)/input_capture_test $(OUT)/settings_test $(OUT)/settings_file_test $(OUT)/ui_host_test $(OUT)/party_data_test $(OUT)/action_queue_test $(OUT)/xmenu_test $(OUT)/battle_menu_test $(OUT)/keyboard_test $(OUT)/pokedex_test $(OUT)/native_screens_test $(OUT)/bag_test $(OUT)/map_test $(OUT)/party_menu_test $(OUT)/boxes_test $(OUT)/field_settle_test $(OUT)/catch_scenes_test $(OUT)/pc_anywhere_test $(OUT)/move_learn_test $(OUT)/rotom_prompt_test $(OUT)/theme_test $(OUT)/screen_buffer_test $(OUT)/poke_icons_test $(OUT)/festival_plaza_test $(OUT)/pelago_test $(OUT)/side_panels_test $(OUT)/battle_widescreen_test $(OUT)/field_fov_test $(OUT)/zmove_text_test

.DEFAULT_GOAL := all

TESTS += $(OUT)/ride_pager_test
RIDE_PAGER_PREVIEW := $(OUT)/ride-pager-preview.ppm
TESTS += $(OUT)/blur_test $(OUT)/filter_test

$(OUT)/filter_test: filter_test.cpp ../Sources/Settings.cpp ../Sources/SettingsFile.cpp ../Includes/Settings.hpp ../Includes/SettingsFile.hpp
	@mkdir -p $(OUT)
	$(CXX) $(CXXFLAGS) filter_test.cpp $(SETTINGS_SRCS) -o $@

$(OUT)/blur_test: blur_test.cpp ../Includes/UI/ColumnMapping.hpp ../Includes/UI/QuadLayout.hpp ../Includes/UI/Raster.hpp ../Includes/Settings.hpp
	@mkdir -p $(OUT)
	$(CXX) $(CXXFLAGS) blur_test.cpp -o $@
TESTS += $(OUT)/panel_command_test

$(OUT)/panel_host.hpp: panel_command_test.py panel_host_stubs.hpp ../Sources/Panel.cpp ../Includes/Framebuffer.hpp
	$(PYTHON) -I panel_command_test.py --generate $@

$(OUT)/panel_command_test: panel_command_test.cpp $(OUT)/panel_host.hpp $(wildcard ../Includes/UI/*.hpp) ../Includes/Settings.hpp
	$(CXX) $(CXXFLAGS) -Wno-unused-function panel_command_test.cpp -o $@

$(OUT)/hires_test: hires_test.cpp ../Sources/UI/Raster.cpp ../Sources/UI/Record.cpp ../Sources/UI/Text.cpp ../Sources/UI/Font.cpp ../Sources/UI/Layer.cpp $(wildcard ../Includes/UI/*.hpp)
	@mkdir -p $(OUT)
	$(CXX) $(CXXFLAGS) hires_test.cpp ../Sources/UI/Raster.cpp ../Sources/UI/Record.cpp ../Sources/UI/Text.cpp ../Sources/UI/Font.cpp ../Sources/UI/Layer.cpp $(SETTINGS_SRCS) -o $@

$(OUT)/record_test: record_test.cpp ../Sources/UI/Raster.cpp ../Sources/UI/Record.cpp $(wildcard ../Includes/UI/*.hpp)
	@mkdir -p $(OUT)
	$(CXX) $(CXXFLAGS) record_test.cpp ../Sources/UI/Raster.cpp ../Sources/UI/Record.cpp -o $@

$(OUT)/image_test: image_test.cpp ../Sources/UI/Raster.cpp ../Sources/UI/Record.cpp $(wildcard ../Includes/UI/*.hpp)
	@mkdir -p $(OUT)
	$(CXX) $(CXXFLAGS) image_test.cpp ../Sources/UI/Raster.cpp ../Sources/UI/Record.cpp -o $@

all: run

$(OUT)/band_column_test: band_column_test.cpp ../Sources/UI/Layer.cpp ../Sources/UI/Raster.cpp ../Sources/UI/Record.cpp $(wildcard ../Includes/UI/*.hpp) ../Includes/Settings.hpp
	@mkdir -p $(OUT)
	$(CXX) $(CXXFLAGS) band_column_test.cpp ../Sources/UI/Layer.cpp ../Sources/UI/Raster.cpp ../Sources/UI/Record.cpp $(SETTINGS_SRCS) -o $@

$(OUT)/layer_runs_test: layer_runs_test.cpp ../Includes/UI/LayerRuns.hpp
	@mkdir -p $(OUT)
	$(CXX) $(CXXFLAGS) layer_runs_test.cpp -o $@

$(OUT)/input_capture_test: input_capture_test.cpp ../Sources/InputCapture.cpp ../Includes/InputCapture.hpp
	@mkdir -p $(OUT)
	$(CXX) $(CXXFLAGS) input_capture_test.cpp ../Sources/InputCapture.cpp -o $@

$(OUT)/field_settle_test: field_settle_test.cpp ../Includes/FieldSettle.hpp
	@mkdir -p $(OUT)
	$(CXX) $(CXXFLAGS) field_settle_test.cpp -o $@

TESTS += $(OUT)/panel_wait_test
$(OUT)/panel_wait_test: panel_wait_test.cpp ../Includes/PanelWait.hpp
	@mkdir -p $(OUT)
	$(CXX) $(CXXFLAGS) panel_wait_test.cpp -o $@

$(OUT)/catch_scenes_test: catch_scenes_test.cpp ../Includes/CatchScenes.hpp
	@mkdir -p $(OUT)
	$(CXX) $(CXXFLAGS) catch_scenes_test.cpp -o $@

SETTINGS_SRCS := ../Sources/Settings.cpp ../Sources/SettingsFile.cpp
SETTINGS_HDRS := ../Includes/Settings.hpp ../Includes/SettingsFile.hpp

$(OUT)/photo_mode_test: photo_mode_test.cpp ../Sources/PhotoMode.cpp ../Includes/PhotoMode.hpp ../Sources/InputCapture.cpp ../Includes/InputCapture.hpp ../Includes/PcAnywhereRules.hpp $(SETTINGS_SRCS) $(SETTINGS_HDRS)
	@mkdir -p $(OUT)
	$(CXX) $(CXXFLAGS) photo_mode_test.cpp ../Sources/PhotoMode.cpp ../Sources/InputCapture.cpp $(SETTINGS_SRCS) -o $@


$(OUT)/hires_test $(OUT)/band_column_test: $(SETTINGS_SRCS) $(SETTINGS_HDRS)

$(OUT)/quick_save_test: quick_save_test.cpp ../Sources/QuickSaveFlow.cpp ../Includes/QuickSaveRules.hpp ../Includes/PcAnywhereRules.hpp ../Sources/ActionQueue.cpp ../Includes/ActionQueue.hpp $(SETTINGS_SRCS) $(SETTINGS_HDRS)
	@mkdir -p $(OUT)
	$(CXX) $(CXXFLAGS) quick_save_test.cpp ../Sources/QuickSaveFlow.cpp ../Sources/ActionQueue.cpp $(SETTINGS_SRCS) -o $@

$(OUT)/pc_anywhere_test: pc_anywhere_test.cpp ../Includes/PcAnywhereRules.hpp $(SETTINGS_SRCS) $(SETTINGS_HDRS)
	@mkdir -p $(OUT)
	$(CXX) $(CXXFLAGS) pc_anywhere_test.cpp $(SETTINGS_SRCS) -o $@

$(OUT)/zmove_text_test: zmove_text_test.cpp ../Includes/Screens/ZMoveText.hpp
	@mkdir -p $(OUT)
	$(CXX) $(CXXFLAGS) zmove_text_test.cpp -o $@

$(OUT)/field_fov_test: field_fov_test.cpp ../Includes/Widescreen.hpp ../Includes/PcAnywhereRules.hpp $(SETTINGS_SRCS) $(SETTINGS_HDRS)
	@mkdir -p $(OUT)
	$(CXX) $(CXXFLAGS) field_fov_test.cpp $(SETTINGS_SRCS) -o $@
# MSVC: cl /nologo /std:c++17 /EHsc /W4 /WX /I ../Includes field_fov_test.cpp ../Sources/Settings.cpp ../Sources/SettingsFile.cpp /Fe:build/field_fov_test.exe /Fo:build/

$(OUT)/settings_test: settings_test.cpp $(SETTINGS_SRCS) $(SETTINGS_HDRS) ../Includes/FastTextPatches.hpp
	@mkdir -p $(OUT)
	$(CXX) $(CXXFLAGS) settings_test.cpp $(SETTINGS_SRCS) -o $@

$(OUT)/settings_file_test: settings_file_test.cpp $(SETTINGS_SRCS) $(SETTINGS_HDRS)
	@mkdir -p $(OUT)
	$(CXX) $(CXXFLAGS) settings_file_test.cpp $(SETTINGS_SRCS) -o $@

$(OUT)/action_queue_test: action_queue_test.cpp ../Sources/ActionQueue.cpp ../Includes/ActionQueue.hpp ../Includes/Layouts.hpp
	@mkdir -p $(OUT)
	$(CXX) $(CXXFLAGS) action_queue_test.cpp ../Sources/ActionQueue.cpp -o $@

$(OUT)/party_data_test: party_data_test.cpp ../Sources/PartyData.cpp ../Includes/PartyData.hpp
	@mkdir -p $(OUT)
	$(CXX) $(CXXFLAGS) party_data_test.cpp ../Sources/PartyData.cpp -o $@

UI_SRCS  := $(SETTINGS_SRCS) $(addprefix ../Sources/UI/,Raster.cpp Record.cpp Text.cpp Font.cpp Layer.cpp Icons.cpp Glyphs.cpp Demo.cpp) icon_service_stub.cpp lang_stub.cpp
UI_HDRS  := $(wildcard ../Includes/UI/*.hpp) ../Includes/Settings.hpp
PREVIEW  := ../analysis/private/ui-demo.png
XMENU_PREVIEW := ../analysis/private/xmenu-preview.ppm
KEYBOARD_PREVIEW := ../analysis/private/keyboard-preview.ppm
DEX_PREVIEW := ../analysis/private/pokedex-preview
BAG_PREVIEW := ../analysis/private/bag-preview.ppm

$(OUT)/xmenu_test: xmenu_test.cpp ../Sources/Screens/XMenuGrid.cpp ../Includes/Screens/XMenuGrid.hpp                    ../Sources/ActionQueue.cpp ../Includes/ActionQueue.hpp ../Includes/Layouts.hpp $(UI_SRCS) $(UI_HDRS)
	@mkdir -p $(OUT)
	$(CXX) $(CXXFLAGS) xmenu_test.cpp ../Sources/Screens/XMenuGrid.cpp ../Sources/ActionQueue.cpp $(THEME_SRCS) $(UI_SRCS) -o $@

$(OUT)/keyboard_test: keyboard_test.cpp ../Sources/Screens/KeyboardGrid.cpp ../Includes/Screens/KeyboardGrid.hpp                     ../Sources/ActionQueue.cpp ../Includes/ActionQueue.hpp ../Includes/Layouts.hpp $(UI_SRCS) $(UI_HDRS)
	@mkdir -p $(OUT)
	$(CXX) $(CXXFLAGS) keyboard_test.cpp ../Sources/Screens/KeyboardGrid.cpp ../Sources/ActionQueue.cpp $(THEME_SRCS) $(UI_SRCS) -o $@

$(OUT)/pokedex_test: pokedex_test.cpp ../Sources/Screens/PokedexList.cpp ../Includes/Screens/PokedexList.hpp $(UI_SRCS) $(UI_HDRS)
	@mkdir -p $(OUT)
	$(CXX) $(CXXFLAGS) pokedex_test.cpp ../Sources/Screens/PokedexList.cpp $(THEME_SRCS) $(UI_SRCS) -o $@

SCREEN_SRCS := $(addprefix ../Sources/Screens/,NativeScreen.cpp Options.cpp TrainerPassport.cpp BattleVideo.cpp)
SCREEN_HDRS := $(addprefix ../Includes/Screens/,NativeScreen.hpp Options.hpp TrainerPassport.hpp BattleVideo.hpp)
SCREEN_PREVIEWS := ../analysis/private

$(OUT)/native_screens_test: native_screens_test.cpp $(SCREEN_SRCS) $(SCREEN_HDRS) $(THEME_SRCS)                     ../Sources/ActionQueue.cpp ../Includes/ActionQueue.hpp ../Includes/Layouts.hpp $(UI_SRCS) $(UI_HDRS)
	@mkdir -p $(OUT)
	$(CXX) $(CXXFLAGS) native_screens_test.cpp $(SCREEN_SRCS) ../Sources/ActionQueue.cpp $(THEME_SRCS) $(UI_SRCS) -o $@

BAG_SRCS := $(addprefix ../Sources/UI/,GameAssets.cpp Theme.cpp) ../Sources/RomfsText.cpp ../Sources/PartyData.cpp

$(OUT)/bag_test: bag_test.cpp ../Sources/Screens/BagList.cpp ../Sources/Screens/PartyMenu.cpp ../Includes/Screens/BagList.hpp $(BAG_SRCS)                   ../Sources/ActionQueue.cpp ../Includes/ActionQueue.hpp ../Includes/Layouts.hpp $(UI_SRCS) $(UI_HDRS)
	@mkdir -p $(OUT)
	$(CXX) $(CXXFLAGS) bag_test.cpp ../Sources/Screens/BagList.cpp ../Sources/ActionQueue.cpp ../Sources/Screens/PartyMenu.cpp $(BAG_SRCS) $(UI_SRCS) -o $@
MAP_PREVIEW := ../analysis/private/map-preview.ppm
PLACE_GARC  ?= ../analysis/private/romfs-base/a/0/3/2

# PLACE_GARC: the user's own English text GARC (a/0/3/2), for the real
# place-name check; skipped if missing (CI).
MAP_SRCS := ../Sources/Screens/MapView.cpp ../Sources/UI/GameAssets.cpp ../Sources/UI/Theme.cpp ../Sources/RomfsText.cpp ../Sources/PartyData.cpp

$(OUT)/map_test: map_test.cpp $(MAP_SRCS) ../Includes/Screens/MapView.hpp ../Includes/Where.hpp ../Includes/RomfsText.hpp ../Includes/PartyData.hpp $(UI_SRCS) $(UI_HDRS)
	@mkdir -p $(OUT)
	$(CXX) $(CXXFLAGS) map_test.cpp $(MAP_SRCS) $(UI_SRCS) -o $@

PARTY_PREVIEW := ../analysis/private/party-preview.ppm ../analysis/private/summary-preview.ppm

PARTY_THEME := ../Sources/UI/GameAssets.cpp ../Sources/UI/Theme.cpp ../Sources/RomfsText.cpp ../Sources/PartyData.cpp
$(OUT)/party_menu_test: party_menu_test.cpp ../Sources/Screens/PartyMenu.cpp ../Includes/Screens/PartyMenu.hpp                         ../Sources/ActionQueue.cpp ../Includes/ActionQueue.hpp ../Includes/Layouts.hpp $(PARTY_THEME) $(UI_SRCS) $(UI_HDRS)
	@mkdir -p $(OUT)
	$(CXX) $(CXXFLAGS) party_menu_test.cpp ../Sources/Screens/PartyMenu.cpp ../Sources/ActionQueue.cpp $(PARTY_THEME) $(UI_SRCS) -o $@

BOXES_PREVIEW := ../analysis/private/boxes-preview.ppm

BOXES_SRCS := ../Sources/BoxData.cpp ../Sources/PartyData.cpp ../Sources/Screens/BoxesGrid.cpp ../Sources/ActionQueue.cpp $(addprefix ../Sources/UI/,GameAssets.cpp Theme.cpp PokeIcons.cpp) ../Sources/RomfsText.cpp
BOXES_HDRS := ../Includes/UI/PokeIcons.hpp ../Includes/BoxData.hpp ../Includes/PartyData.hpp ../Includes/Screens/BoxesGrid.hpp ../Includes/ActionQueue.hpp ../Includes/Layouts.hpp

ICONS_SRCS := $(addprefix ../Sources/UI/,PokeIcons.cpp GameAssets.cpp) ../Sources/RomfsText.cpp ../Sources/PartyData.cpp

$(OUT)/poke_icons_test: poke_icons_test.cpp $(ICONS_SRCS) $(UI_SRCS) $(UI_HDRS)
	@mkdir -p $(OUT)
	$(CXX) $(CXXFLAGS) poke_icons_test.cpp $(ICONS_SRCS) $(UI_SRCS) -o $@

$(OUT)/boxes_test: boxes_test.cpp $(BOXES_SRCS) $(BOXES_HDRS) $(UI_SRCS) $(UI_HDRS)
	@mkdir -p $(OUT)
	$(CXX) $(CXXFLAGS) boxes_test.cpp $(BOXES_SRCS) $(UI_SRCS) -o $@

LEARN_PREVIEW := ../analysis/private/move-learn-preview.ppm
MOVE_GARC     ?= ../analysis/private/romfs-base/a/0/1/1

# MOVE_GARC: the user's own move data GARC (a/0/1/1), for the real move
# check; skipped if missing (CI).
LEARN_SRCS := ../Sources/Screens/MoveLearnMenu.cpp ../Sources/Screens/BattleMenu.cpp ../Sources/Screens/PartyMenu.cpp ../Sources/MoveData.cpp ../Sources/RomfsText.cpp ../Sources/PartyData.cpp ../Sources/ActionQueue.cpp ../Sources/UI/GameAssets.cpp ../Sources/UI/Theme.cpp
LEARN_HDRS := ../Includes/Screens/MoveLearnMenu.hpp ../Includes/Screens/BattleMenu.hpp ../Includes/MoveData.hpp ../Includes/RomfsText.hpp ../Includes/ActionQueue.hpp ../Includes/Layouts.hpp

$(OUT)/move_learn_test: move_learn_test.cpp $(LEARN_SRCS) $(LEARN_HDRS) $(UI_SRCS) $(UI_HDRS)
	@mkdir -p $(OUT)
	$(CXX) $(CXXFLAGS) move_learn_test.cpp $(LEARN_SRCS) $(UI_SRCS) -o $@

ROTOM_PREVIEW := ../analysis/private/rotom-preview.ppm
ROTOM_SRCS := ../Sources/Screens/RotomPromptView.cpp ../Sources/UI/GameAssets.cpp ../Sources/UI/Theme.cpp ../Sources/RomfsText.cpp ../Sources/PartyData.cpp

$(OUT)/rotom_prompt_test: rotom_prompt_test.cpp $(ROTOM_SRCS) ../Includes/Screens/RotomPromptView.hpp ../Includes/RomfsText.hpp ../Includes/PartyData.hpp $(UI_SRCS) $(UI_HDRS)
	@mkdir -p $(OUT)
	$(CXX) $(CXXFLAGS) rotom_prompt_test.cpp $(ROTOM_SRCS) $(UI_SRCS) -o $@

# The USUM theme and the game asset decoders, all on synthetic data.
THEME_SRCS := $(addprefix ../Sources/UI/,GameAssets.cpp Theme.cpp ThemeDemo.cpp) ../Sources/RomfsText.cpp ../Sources/PartyData.cpp
THEME_PREVIEW := ../analysis/private

$(OUT)/ride_pager_test: ride_pager_test.cpp ../Sources/Screens/RidePager.cpp ../Includes/Screens/RidePager.hpp ../Sources/Screens/NativeScreen.cpp ../Sources/ActionQueue.cpp ../Includes/Layouts.hpp $(THEME_SRCS) $(UI_SRCS) $(UI_HDRS)
	@mkdir -p $(OUT)
	$(CXX) $(CXXFLAGS) ride_pager_test.cpp ../Sources/Screens/RidePager.cpp ../Sources/Screens/NativeScreen.cpp ../Sources/ActionQueue.cpp $(THEME_SRCS) $(UI_SRCS) -o $@

$(OUT)/theme_test: theme_test.cpp $(THEME_SRCS) ../Includes/RomfsText.hpp ../Includes/PartyData.hpp $(UI_SRCS) $(UI_HDRS)
	@mkdir -p $(OUT)
	$(CXX) $(CXXFLAGS) theme_test.cpp $(THEME_SRCS) $(UI_SRCS) -o $@

$(OUT)/pillarbox_test: pillarbox_test.cpp ../Includes/Screens/XMenuGrid.hpp ../Sources/Screens/XMenuGrid.cpp ../Sources/ActionQueue.cpp $(THEME_SRCS) $(UI_SRCS) $(UI_HDRS)
	@mkdir -p $(OUT)
	$(CXX) $(CXXFLAGS) pillarbox_test.cpp ../Sources/Screens/XMenuGrid.cpp ../Sources/ActionQueue.cpp $(THEME_SRCS) $(UI_SRCS) -o $@

$(OUT)/ui_host_test: ui_host_test.cpp $(UI_SRCS) $(UI_HDRS)
	@mkdir -p $(OUT)
	$(CXX) $(CXXFLAGS) ui_host_test.cpp $(UI_SRCS) -o $@

BATTLE_SRCS := $(addprefix ../Sources/Screens/,BattleMenu.cpp BattleMenuDraw.cpp PartyMenu.cpp XMenuGrid.cpp) ../Sources/ActionQueue.cpp $(THEME_SRCS)
BATTLE_PREVIEW := ../analysis/private

$(OUT)/battle_menu_test: battle_menu_test.cpp $(BATTLE_SRCS) ../Includes/Screens/BattleMenu.hpp ../Includes/BattleRules.hpp ../Includes/Screens/PartyMenu.hpp ../Includes/Layouts.hpp $(UI_SRCS) $(UI_HDRS)
	@mkdir -p $(OUT)
	$(CXX) $(CXXFLAGS) battle_menu_test.cpp $(BATTLE_SRCS) $(UI_SRCS) -o $@

# glibc deprecates mallinfo (newlib on the 3DS has no mallinfo2).
$(OUT)/screen_buffer_test: screen_buffer_test.cpp ../Sources/UI/ScreenBuffer.cpp $(UI_SRCS) $(UI_HDRS)
	@mkdir -p $(OUT)
	$(CXX) $(CXXFLAGS) -Wno-deprecated-declarations screen_buffer_test.cpp ../Sources/UI/ScreenBuffer.cpp $(UI_SRCS) -o $@

$(OUT)/pelago_test: pelago_test.cpp pelago_samples.hpp ../Sources/Screens/Pelago.cpp ../Includes/Screens/Pelago.hpp ../Sources/Screens/NativeScreen.cpp ../Sources/ActionQueue.cpp ../Includes/Layouts.hpp $(THEME_SRCS) $(UI_SRCS) $(UI_HDRS)
	@mkdir -p $(OUT)
	$(CXX) $(CXXFLAGS) pelago_test.cpp ../Sources/Screens/Pelago.cpp ../Sources/Screens/NativeScreen.cpp ../Sources/ActionQueue.cpp $(THEME_SRCS) $(UI_SRCS) -o $@

$(OUT)/festival_plaza_test: festival_plaza_test.cpp festival_plaza_samples.hpp ../Sources/Screens/FestivalPlaza.cpp ../Includes/Screens/FestivalPlaza.hpp ../Sources/Screens/NativeScreen.cpp ../Sources/ActionQueue.cpp ../Includes/Layouts.hpp $(THEME_SRCS) $(UI_SRCS) $(UI_HDRS)
	@mkdir -p $(OUT)
	$(CXX) $(CXXFLAGS) festival_plaza_test.cpp ../Sources/Screens/FestivalPlaza.cpp ../Sources/Screens/NativeScreen.cpp ../Sources/ActionQueue.cpp $(THEME_SRCS) $(UI_SRCS) -o $@

$(OUT)/battle_widescreen_test: battle_widescreen_test.cpp ../Includes/BattleWidescreen.hpp
	@mkdir -p $(OUT)
	$(CXX) $(CXXFLAGS) battle_widescreen_test.cpp -o $@
# MSVC equivalent (Developer Command Prompt, from tests/):
# cl /nologo /std:c++17 /EHsc /W4 /WX /I ../Includes battle_widescreen_test.cpp /Fe:build/battle_widescreen_test.exe /Fo:build/battle_widescreen_test.obj

SIDE_PANEL_SRCS := ../Sources/SidePanelsView.cpp ../Sources/UI/Raster.cpp ../Sources/UI/Record.cpp ../Sources/UI/Text.cpp ../Sources/UI/Font.cpp $(SETTINGS_SRCS)
$(OUT)/side_panels_test: side_panels_test.cpp $(SIDE_PANEL_SRCS) ../Includes/SidePanels.hpp ../Includes/BattleWidescreen.hpp $(UI_HDRS) $(SETTINGS_HDRS)
	@mkdir -p $(OUT)
	$(CXX) $(CXXFLAGS) side_panels_test.cpp $(SIDE_PANEL_SRCS) -o $@

run: $(TESTS)
	./$(OUT)/ride_pager_test $(RIDE_PAGER_PREVIEW)
	./$(OUT)/photo_mode_test
	./$(OUT)/festival_plaza_test $(OUT)
	./$(OUT)/filter_test
	$(PYTHON) -I filter_command_test.py
	@mkdir -p previews
	./$(OUT)/side_panels_test previews
	./$(OUT)/field_fov_test
	./$(OUT)/zmove_text_test
	./$(OUT)/pelago_test $(OUT)
	./$(OUT)/blur_test
	$(PYTHON) -I blur_command_test.py
	./$(OUT)/battle_widescreen_test
	$(PYTHON) -I panel_command_test.py
	./$(OUT)/panel_command_test
	./$(OUT)/image_test
	./$(OUT)/hires_test
	./$(OUT)/band_column_test
	./$(OUT)/layer_runs_test
	./$(OUT)/input_capture_test
	./$(OUT)/settings_test
	./$(OUT)/settings_file_test
	./$(OUT)/field_settle_test
	./$(OUT)/panel_wait_test
	./$(OUT)/catch_scenes_test
	./$(OUT)/quick_save_test
	./$(OUT)/record_test
	./$(OUT)/pc_anywhere_test
	./$(OUT)/party_data_test
	./$(OUT)/action_queue_test
	@mkdir -p $(BATTLE_PREVIEW)
	./$(OUT)/battle_menu_test $(BATTLE_PREVIEW)
	./$(OUT)/screen_buffer_test
	$(PYTHON) -I ../tools/gen_layouts.py --check
	@mkdir -p $(dir $(PREVIEW))
	./$(OUT)/ui_host_test $(PREVIEW)
	./$(OUT)/pillarbox_test ../analysis/private
	./$(OUT)/xmenu_test $(XMENU_PREVIEW)
	./$(OUT)/keyboard_test $(KEYBOARD_PREVIEW)
	./$(OUT)/pokedex_test $(DEX_PREVIEW)
	./$(OUT)/native_screens_test $(SCREEN_PREVIEWS)
	./$(OUT)/bag_test $(BAG_PREVIEW)
	./$(OUT)/map_test $(MAP_PREVIEW) $(PLACE_GARC)
	./$(OUT)/party_menu_test $(PARTY_PREVIEW)
	./$(OUT)/poke_icons_test
	./$(OUT)/boxes_test $(BOXES_PREVIEW)
	./$(OUT)/move_learn_test $(LEARN_PREVIEW) $(MOVE_GARC)
	./$(OUT)/rotom_prompt_test $(ROTOM_PREVIEW) $(PLACE_GARC)
	./$(OUT)/theme_test $(THEME_PREVIEW)
	$(PYTHON) -I sigscan_test.py $(CODE_BIN)

clean:
	rm -rf $(OUT)

.PHONY: all run clean
