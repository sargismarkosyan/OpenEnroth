#pragma once

#include <deque>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "Library/Lod/LodReader.h"

#include "Utility/Memory/Blob.h"

struct Actor_MM6;
struct SpawnPoint;

/**
 * Lets the player walk around in an MM6 map. People and monsters are there, but nobody fights. There
 * are no events and no game UI, the action key opens all doors nearby.
 */
class Mm6MapViewer {
 public:
    /**
     * @param mapName                   Map name without the extension, e.g. "oute3".
     */
    explicit Mm6MapViewer(std::string_view mapName);

    /**
     * Shows the map until the player presses Esc or closes the window.
     *
     * @param exitAfterStart            Whether to save a screenshot and return as soon as the map is on the screen.
     */
    void run(bool exitAfterStart);

 private:
    void loadMap();
    [[nodiscard]] Blob readMapFile(std::string_view extension) const;
    void loadIndoor(const Blob &blob);
    void loadOutdoor(const Blob &blob);
    void loadActors(std::span<const Actor_MM6> actors, std::span<const SpawnPoint> spawnPoints);
    void triggerNearbyDoors();

 private:
    std::string _mapName;
    std::deque<LodReader> _lods; // Archives with maps, the ones that override others come first.
};
