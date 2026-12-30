#pragma once

#include <deque>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "Library/Lod/LodReader.h"

#include "Utility/Memory/Blob.h"

struct Actor_MM6;
struct Chest_MM6;
class MapDestination;
struct SpawnPoint;
struct SpriteObject_MM6;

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
     * Loads the map. Needs the tables that `Engine::SecondaryInitialization` loads.
     *
     * @param restorePartyPosition      Whether the party is already in place, false puts it at the start point.
     * @param reputation                Reputation of the party, nothing if it comes with the saved map.
     * @throws Exception                If there is no such map, or it has no place to start at.
     */
    void load(bool restorePartyPosition = false, std::optional<int> reputation = 0);

    /**
     * Advances the world by one frame, and moves the party to another map if it's leaving this one.
     */
    void update();

    /**
     * Moves the party to `Engine::_pendingTransition`, or ends the game if the world is doomed.
     */
    void changeMap();

    /**
     * @return                          Whether the game is lost once the party leaves the map or dies. That's so in the
     *                                  Hive after its reactor is destroyed, until the party has won.
     */
    [[nodiscard]] bool isWorldDoomed() const;

 private:
    void loadMap(const MapDestination &destination, std::optional<int> reputation, bool restorePartyPosition = false);
    [[nodiscard]] Blob readMapFile(std::string_view extension) const;
    void loadIndoor(const Blob &blob, bool isLoadingSave);
    void loadOutdoor(const Blob &blob, bool isLoadingSave);
    void updateSky();
    void loadActors(std::span<const Actor_MM6> actors, std::span<const SpawnPoint> spawnPoints);
    void createPeople();
    void loadItems(std::span<const SpriteObject_MM6> spriteObjects, std::span<const Chest_MM6> chests);

 private:
    std::string _mapName;
    std::deque<LodReader> _lods; // Archives with maps, the ones that override others come first.
};
