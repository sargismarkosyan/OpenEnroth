#pragma once

#include <deque>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "Library/Lod/LodReader.h"

#include "Utility/Memory/Blob.h"

struct Actor_MM6;
class MapDestination;
struct SpawnPoint;

/**
 * Lets the player walk around in MM6 maps. People and monsters are there, but nobody fights. Events that need a game
 * UI, like entering a house, do nothing.
 */
class Mm6MapViewer {
 public:
    /**
     * @param mapName                   Map name without the extension, e.g. "oute3".
     */
    explicit Mm6MapViewer(std::string_view mapName);

    /**
     * Loads the map and puts the party at its start point. Needs the tables that `Engine::SecondaryInitialization`
     * loads.
     *
     * @throws Exception                If there is no such map, or it has no place to start at.
     */
    void load();

    /**
     * Advances the world by one frame, and moves the party to another map if it's leaving this one.
     */
    void update();

    /**
     * Runs the event of the door, lever or another object in front of the party, if there is one.
     */
    void interact();

    /**
     * Loads the tables and shows the map without menus until the player presses Esc or closes the window.
     *
     * @param exitAfterStart            Whether to save a screenshot and return as soon as the map is on the screen.
     */
    void run(bool exitAfterStart);

 private:
    void loadTables();
    void loadMap(const MapDestination &destination);
    [[nodiscard]] Blob readMapFile(std::string_view extension) const;
    void loadIndoor(const Blob &blob);
    void loadOutdoor(const Blob &blob);
    void loadActors(std::span<const Actor_MM6> actors, std::span<const SpawnPoint> spawnPoints);

 private:
    std::string _mapName;
    std::deque<LodReader> _lods; // Archives with maps, the ones that override others come first.
};
