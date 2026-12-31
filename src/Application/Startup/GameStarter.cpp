#include "GameStarter.h"

#include <cassert>
#include <utility>
#include <string>
#include <vector>
#include <memory>

#include "Application/GameConfig.h"
#include "Application/Game.h"
#include "Application/GameWindowHandler.h"
#include "Application/GameTraceHandler.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/EngineIocContainer.h"
#include "Engine/Party.h"
#include "Engine/SaveLoad.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Graphics/Renderer/RendererFactory.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Components/Trace/EngineTracePlayer.h"
#include "Engine/Components/Trace/EngineTraceRecorder.h"
#include "Engine/Components/Trace/EngineTraceSimplePlayer.h"
#include "Engine/Components/Trace/EngineTraceSimpleRecorder.h"
#include "Engine/Components/Trace/EngineTraceStateAccessor.h"
#include "Engine/Components/Control/EngineControlComponent.h"
#include "Engine/Components/Control/EngineController.h"
#include "Engine/Components/Deterministic/EngineDeterministicComponent.h"
#include "Engine/Components/Random/EngineRandomComponent.h"

#include "GUI/GUIWindow.h"
#include "GUI/Overlay/OverlaySystem.h"

#include "Io/KeyboardController.h"

#include "Library/Environment/Interface/Environment.h"
#include "Library/Platform/Application/PlatformApplication.h"
#include "Library/Logger/Logger.h"
#include "Library/Image/Png.h"
#include "Library/Platform/Interface/Platform.h"
#include "Library/Platform/Null/NullPlatform.h"
#include "Library/FileSystem/Memory/MemoryFileSystem.h"

#include "Scripting/AudioBindings.h"
#include "Scripting/ConfigBindings.h"
#include "Scripting/OverlayBindings.h"
#include "Scripting/GameBindings.h"
#include "Scripting/InputBindings.h"
#include "Scripting/InputScriptEventHandler.h"
#include "Scripting/LoggerBindings.h"
#include "Scripting/PlatformBindings.h"
#include "Scripting/RendererBindings.h"
#include "Scripting/ScriptingSystem.h"

#include "Utility/Exception.h"
#include "Utility/System/Fs.h"

#include "CrashReport.h"
#include "PathResolver.h"

constexpr std::string_view configName = "openenroth.ini";

static bool isMm6Options(const GameStarterOptions &options) {
    return options.mm6 || !options.mm6Map.empty();
}

static bool validatePath(const GameStarterOptions &options, PathView dataPath, std::string *missingFile) {
    return isMm6Options(options) ? validateMm6Path(dataPath, missingFile) : validateMm7Path(dataPath, missingFile);
}

GameStarter::GameStarter(GameStarterOptions options): _options(std::move(options)) {
    // Note: basic logging is initialized in LogStarter constructor, so it's safe to log here.
    Engine::LogEngineBuildInfo();

    try {
        initialize();
    } catch (const std::exception &e) {
        MM_CRITICAL("Terminated with exception: {}", e.what());
        throw;
    }
}

void GameStarter::initialize() {
    // Init environment.
    _environment = Environment::createStandardEnvironment();

    // Resolve user path & create user fs.
    resolveUserPath(_environment.get(), &_options);
    _fsStarter.initUserFs(_options.ramFsUserData, _options.userPath);
    MM_INFO("Using user path '{}'.", ufs->displayPath(""));

    // Init config.
    _config = std::make_shared<GameConfig>();
    _config->reset();
    if (isMm6Options(_options)) {
        _config->graphics.Fog.setValue(false); // The original MM6 has no haze at the horizon.
        if (!_options.ramFsUserData)
            _config->window.Mode.setValue(WINDOW_MODE_FULLSCREEN_BORDERLESS);
    }
    if (ufs->exists(configName)) {
        _config->load(ufs->openForReading(configName).get());
        MM_INFO("Configuration file '{}' loaded!", ufs->displayPath(configName));
    } else {
#ifdef OE_DISTRIBUTION_BUILD
        _config->window.Mode.setValue(WINDOW_MODE_FULLSCREEN_BORDERLESS);
#endif
        MM_INFO("Could not read configuration file '{}'! Loaded default configuration instead!", ufs->displayPath(configName));
    }
    MM_INFO("Built in resource override is {}.", _config->debug.OverrideBuiltInResources.value() ? "enabled" : "disabled");

    // Patch config.
    if (_options.quickStart) {
        _config->graphics.GenerateTiles.setValue(false);
        _config->graphics.Saturation.setValue(1.0f);
        _config->graphics.Lightness.setValue(1.0f);
    }

    if (isMm6Options(_options)) {
        _config->graphics.GenerateTiles.setValue(false); // Transitions are generated from MM7 tiles.
        // MM6 renders textures and sprite palettes at native saturation/lightness rather than MM7's 0.65/1.10 wash.
        _config->graphics.Saturation.setValue(1.0f);
        _config->graphics.Lightness.setValue(1.0f);
    }

    // Finish logger init now that we have user fs and know the desired log level.
    _logStarter.initialize(ufs, _options.logLevel ? *_options.logLevel : _config->debug.LogLevel.value());

    // Resolve data path, create data fs.
    // TODO(captainurist): actually move datapath to config?
    resolveDataPath(_environment.get(), &_options);
    _fsStarter.initDataFs(_options.dataPath, _config->debug.OverrideBuiltInResources.value());
    MM_INFO("Using data path '{}'.", _options.dataPath); // Can't use dfs->displayPath("") b/c it'll show "embedded://"...

    // Migrate saves if needed. We don't migrate anything else.
    if (_options.mm6Map.empty() && !_options.ramFsUserData && _options.dataPath.normalized() != _options.userPath.normalized())
        migrateSaves();

    // Create platform.
    if (_options.headless) {
        _platform = std::make_unique<NullPlatform>(NullPlatformOptions());
    } else {
        _platform = Platform::createStandardPlatform();
    }

    // Prepare OpenAL settings. Unfortunately the only way to do this is by manipulating the env variables.
    // If we don't do this, game tests in GH action on macos-14 will hang for 9 min on init.
    if (_options.headless)
        _environment->setenv("ALSOFT_DRIVERS", "null");

    // Can validate the resolved data path now.
    failOnInvalidPath(_options, _platform.get());

    // Create application.
    _application = std::make_unique<PlatformApplication>(_platform.get());
    ::application = _application.get();
    ::platform = _application->platform();
    ::eventLoop = _application->eventLoop();
    ::window = _application->window();
    ::eventHandler = _application->eventHandler();
    ::openGLContext = _application->openGLContext(); // OK to store into a global even if not yet initialized

    // On linux the only way to set window icon is through an API call. On other OSes this is handled by external
    // mechanisms.
#if defined(__linux__) && !defined(__ANDROID__)
    window->setIcon(png::decode(dfs->read("images/OpenEnroth.png")));
#endif

    // Install & set up components.
    //
    // Notes:
    // 1. Component installed last will be the 1st in the processing chain.
    // 2. `EngineControlComponent` should be the last in the chain b/c it's generating events from inside the
    //    `processMessages()` handler.
    // 3. `EngineTraceSimpleRecorder` should be placed in the chain after `EngineDeterministicComponent`. Deterministic
    //    component updates tick count in `swapBuffers()`, and then trace component stores the updated value in a
    //    recorded `PaintEvent`.
    // 4. `KeyboardController` should be placed after GameWindowHandler.
    // 5. `GameTraceHandler` should come before other input handlers, otherwise Ctrl+Shift+R will open up the rest menu.
    _application->installComponent(std::make_unique<EngineControlComponent>());
    _application->installComponent(std::make_unique<EngineTraceSimpleRecorder>());
    _application->installComponent(std::make_unique<EngineTraceSimplePlayer>());
    _application->installComponent(std::make_unique<EngineDeterministicComponent>());
    _application->installComponent(std::make_unique<EngineTraceRecorder>());
    _application->installComponent(std::make_unique<EngineTracePlayer>());
    _application->installComponent(std::make_unique<EngineRandomComponent>());
    _application->installComponent(std::make_unique<KeyboardController>());
    _application->installComponent(std::make_unique<GameWindowHandler>());
    _application->installComponent(std::make_unique<GameTraceHandler>());
    _application->component<EngineRandomComponent>()->setTracing(_options.tracingRng);

    // Init main window. Should happen before the renderer init, which depends on window dimensions & mode.
    _application->component<GameWindowHandler>()->UpdateWindowFromConfig(_config.get());

    // Init renderer.
    RendererType rendererType = _options.headless ? RENDERER_NULL : _config->graphics.Renderer.value();
    _renderer = RendererFactory().createRenderer(rendererType, _config);
    ::render = _renderer.get();
    _renderer->Initialize();

    // Init overlays.
    _overlaySystem = std::make_unique<OverlaySystem>(*_renderer, *_application); // Inits the renderer's ImGui backend, so the renderer must be initialized.

    // Init io.
    ::keyboardActionMapping = std::make_shared<Io::KeyboardActionMapping>(_config);;
    ::keyboardInputHandler = std::make_shared<Io::KeyboardInputHandler>(_application->component<KeyboardController>(),
        keyboardActionMapping
    );
    ::mouse = EngineIocContainer::ResolveMouse();

    // Init engine.
    _engine = std::make_unique<Engine>(_config, *_overlaySystem);
    ::engine = _engine.get();
    _engine->Initialize();

    // Init game.
    _game = std::make_unique<Game>(_application.get(), _config);

    // Init scripting system.
    _scriptingSystem = std::make_unique<ScriptingSystem>("scripts", "init.lua", *_application, *_logStarter.rootSink());
    _scriptingSystem->addBindings<LoggerBindings>("log");
    _scriptingSystem->addBindings<GameBindings>("game");
    _scriptingSystem->addBindings<ConfigBindings>("config");
    _scriptingSystem->addBindings<PlatformBindings>("platform", *_application);
    _scriptingSystem->addBindings<InputBindings>("input", *_application->component<InputScriptEventHandler>());
    _scriptingSystem->addBindings<OverlayBindings>("overlay", *_overlaySystem);
    _scriptingSystem->addBindings<AudioBindings>("audio");
    _scriptingSystem->addBindings<RendererBindings>("renderer");
    _scriptingSystem->executeEntryPoint();
}

GameStarter::~GameStarter() {
    _application->removeComponent<EngineControlComponent>(); // Join the control thread first.

    _game.reset();
    _engine.reset();
    _overlaySystem.reset();
    _scriptingSystem.reset();
    _renderer.reset();

    ::engine = nullptr;
    ::render = nullptr;
    ::application = nullptr;
    ::platform = nullptr;
    ::eventLoop = nullptr;
    ::window = nullptr;
    ::eventHandler = nullptr;
    ::openGLContext = nullptr;
}

void GameStarter::resolveUserPath(Environment *environment, GameStarterOptions *options) {
    if (options->userPath.isEmpty())
        options->userPath = resolveMm7UserPath(environment);
}

void GameStarter::resolveDataPath(Environment *environment, GameStarterOptions *options) {
    std::vector<Path> candidates;
    if (!options->dataPath.isEmpty()) {
        candidates.push_back(options->dataPath);
    } else {
        candidates = isMm6Options(*options) ? resolveMm6Paths(environment) : resolveMm7Paths(environment);
    }

    // TODO(captainurist): show this in a message box once we have proper user-facing error reporting.
    if (candidates.empty())
        throw Exception("Couldn't find any folder to look for game data in");

    for (int i = 0; i < candidates.size(); i++) {
        std::string missingFile;
        if (!fs::exists(candidates[i])) {
            MM_INFO("Data path #{} ('{}') doesn't exist.", i + 1, candidates[i]);
        } else if (!validatePath(*options, candidates[i], &missingFile)) {
            MM_INFO("Data path #{} ('{}') is missing file '{}'.", i + 1, candidates[i], missingFile);
        } else {
            MM_INFO("Data path #{} ('{}') is OK!", i + 1, candidates[i]);
            options->dataPath = std::move(candidates[i]);
            break;
        }
    }

    // Just use the last data path if all paths are invalid. We'll throw later.
    if (options->dataPath.isEmpty())
        options->dataPath = candidates.back();
}

void GameStarter::failOnInvalidPath(const GameStarterOptions &options, Platform *platform) {
    std::string missingFile;
    if (validatePath(options, options.dataPath, &missingFile))
        return;

    std::string message = fmt::format(
        "Required file '{}' not found.\n"
        "\n"
        "You should acquire licensed copy of M&M {} and copy its resources to {}.",
        missingFile,
        isMm6Options(options) ? "VI" : "VII",
        options.dataPath
    );
    platform->showMessageBox("CRITICAL ERROR: missing resources", message);
    throw Exception("Data folder '{}' validation failed, missing '{}'", options.dataPath, missingFile);
}

void GameStarter::migrateSaves() {
    MM_INFO("Migrating save files from '{}' to '{}'...", dfs->displayPath("saves"), ufs->displayPath("saves"));

    if (ufs->exists("saves") && !ufs->ls("saves").empty()) {
        MM_INFO("    Target saves directory is not empty, skipping saves migration.");
    } else if (!dfs->exists("saves")) {
        MM_INFO("    No save files to migrate.");
    } else {
        for (const DirectoryEntry &entry : dfs->ls("saves")) {
            if (entry.type == FILE_REGULAR) {
                std::string path = fmt::format("saves/{}", entry.name);
                ufs->write(path, dfs->read(path));
                MM_INFO("    Copied '{}'.", entry.name);
            }
        }
    }
}

void GameStarter::run() {
    if (_options.exitAfterStart && _options.mm6Map.empty()) {
        if (_options.mm6) {
            _application->component<EngineControlComponent>()->runControlRoutine([] (EngineController *game) {
                auto snap = [&] (std::string_view name) {
                    game->tick(3);
                    RgbaImage img;
                    game->runGameRoutine([&] {
                        img = render->MakeFullScreenshot();
                    });
                    std::string path = fmt::format("screenshots/{}.png", name);
                    ufs->write(path, png::encode(img));
                    MM_INFO("Saved '{}'.", ufs->displayPath(path));
                };
                game->goToMainMenu();
                snap("01_main_menu");
                // Hover over New Game button.
                game->moveMouse(548, 30);
                snap("02_main_menu_hover");
                // Open Load Game screen.
                game->pressGuiButton("MainMenu_LoadGame");
                game->tick(5);
                snap("03_load_game");
                // Return to Main Menu.
                game->pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
                game->tick(5);
                // Open New Game -> MM6 Segue (Quick Start / Create Party).
                game->pressGuiButton("MainMenu_NewGame");
                game->tick(5);
                snap("03b_new_game_segue");
                // Click Create Party to enter Party Creation.
                game->pressGuiButton("NewGameSegue_CreateParty");
                game->tick(5);
                // Escape ends the name input first, then goes back to the main menu.
                game->pressGuiButton("PartyCreation_NameButton2");
                game->tick(2);
                game->pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
                game->tick(2);
                game->pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
                game->tick(5);
                game->pressGuiButton("MainMenu_NewGame");
                game->tick(5);
                game->pressGuiButton("NewGameSegue_CreateParty");
                game->tick(5);
                snap("04_party_creation");
                // Spend the bonus points on endurance and pick two skills for each character.
                for (int i = 0; i < 4; i++) {
                    game->pressAndReleaseButton(BUTTON_LEFT, 60 + 158 * i, 220);
                    game->tick(1);
                    for (int j = 0; j < (i < 2 ? 13 : 12); j++) {
                        game->pressGuiButton("PartyCreation_Plus");
                        game->tick(1);
                    }
                    game->pressGuiButton("PartyCreation_AvailableSkill0");
                    game->tick(1);
                    game->pressGuiButton("PartyCreation_AvailableSkill1");
                    game->tick(1);
                }
                snap("04b_party_ready");
                // Click OK to enter MM6 outdoor world.
                game->pressGuiButton("PartyCreation_OK");
                game->tick(10);
                snap("05_in_game");
                // Open the character screen by clicking the active portrait, look at every tab and at the rings.
                game->pressGuiButton("Game_Character1");
                game->tick(2);
                snap("05b_stats");
                game->pressAndReleaseKey(PlatformKey::KEY_S);
                snap("05c_skills");
                game->pressAndReleaseKey(PlatformKey::KEY_I);
                snap("05d_inventory");
                game->pressAndReleaseKey(PlatformKey::KEY_A);
                snap("05e_awards");
                game->pressAndReleaseButton(BUTTON_LEFT, 615, 315);
                snap("05f_rings");
                game->pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
                game->tick(3);
                // Look at every book.
                game->pressAndReleaseKey(PlatformKey::KEY_Q);
                snap("05g_quests");
                game->pressAndReleaseKey(PlatformKey::KEY_N);
                snap("05h_notes");
                game->pressAndReleaseKey(PlatformKey::KEY_T);
                snap("05i_calendar");
                game->pressAndReleaseKey(PlatformKey::KEY_M);
                snap("05j_map");
                game->pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
                game->tick(3);
                // Open the rest screen.
                game->pressGuiButton("Game_Rest");
                snap("05k_rest");
                game->pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
                game->tick(3);
                // Open the quick reference.
                game->pressGuiButton("Game_QuickReference");
                snap("05l_quick_reference");
                game->pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
                game->tick(3);
                // Open the spell book.
                game->pressGuiButton("Game_CastSpell");
                snap("05m_spell_book");
                game->pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
                game->tick(3);
                // Verify MM6 QuickSave -> mutate state -> QuickLoad round-trip.
                Vec3f savedPos;
                int savedGold = 0;
                game->runGameRoutine([&] {
                    pParty->SetGold(777);
                    pParty->pos.x += 128.0f;
                    savedPos = pParty->pos;
                    savedGold = pParty->GetGold();
                    quickSaveGame();
                    pParty->SetGold(1);
                    pParty->pos.x -= 500.0f;
                });
                game->tick(3);
                game->runGameRoutine([&] {
                    quickLoadGame();
                });
                game->tick(10);
                game->runGameRoutine([&] {
                    if (pParty->GetGold() != savedGold || std::abs(pParty->pos.x - savedPos.x) > 1.0f || !pMapDeltas.contains("oute3.ddm"))
                        throw Exception("MM6 Save/Load round-trip failed: gold={} (expected {}), pos.x={} (expected {}), hasDelta={}",
                                        pParty->GetGold(), savedGold, pParty->pos.x, savedPos.x, pMapDeltas.contains("oute3.ddm"));
                    MM_INFO("MM6 Save/Load round-trip verified: gold={}, pos.x={}, deltas={}.", pParty->GetGold(), pParty->pos.x, pMapDeltas.size());
                });
                // Press Escape to open Game Menu.
                game->pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
                game->tick(5);
                snap("06_game_menu");
                // Open Options / Controls.
                game->pressGuiButton("GameMenu_Controls");
                game->tick(5);
                snap("07_game_options");
                // Back to Game Menu -> Quit -> Confirm Quit -> Exit.
                game->pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
                game->tick(3);
                game->pressGuiButton("GameMenu_Quit");
                game->tick(2);
                game->pressGuiButton("GameMenu_Quit");
                game->tick(5);
                game->pressGuiButton("MainMenu_ExitGame");
                game->tick(5);
            });
        } else {
            _application->component<EngineControlComponent>()->runControlRoutine([] (EngineController *game) {
                game->exitGame();
            });
        }
    }

    try {
        if (!_options.mm6Map.empty()) {
            _game->runMm6Map(_options.mm6Map, _options.exitAfterStart);
            return;
        }

        _game->run();

        _application->component<GameWindowHandler>()->UpdateConfigFromWindow(_config.get());
        _config->save(ufs->openForWriting(configName).get());
        MM_INFO("Configuration file '{}' saved!", ufs->displayPath(configName));
    } catch (const std::exception &e) {
        // Log the exception so that it goes to all registered loggers.
        MM_CRITICAL("Terminated with exception: {}", e.what());
        writeCrashReport(fmt::format("exception: {}", e.what()), "");
        throw;
    }
}

void GameStarter::runInstrumented(std::function<void(EngineController *)> controlRoutine) {
    assert(!_options.exitAfterStart);

    // Instrumentation implies that we'll be running traces, either hand-crafted, or from files. So calling
    // `prepareForPlayback` here makes sense. This also disables intro videos.
    EngineTraceStateAccessor::prepareForPlayback(_config.get(), {});

    _application->component<EngineControlComponent>()->runControlRoutine([controlRoutine = std::move(controlRoutine)] (EngineController *game) {
        game->tick(10); // Let the game thread initialize everything.

        controlRoutine(game);

        game->exitGame();
    });

    run();
}
