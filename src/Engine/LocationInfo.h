#pragma once

// TODO(captainurist): we also have MapData, rename this into something more sane with Map- prefix.
struct LocationInfo {
    int respawnCount = 0; // Number of times a location was respawned, including the initial spawn.
    int lastRespawnDay = 0; // Day of the last respawn (days since GameTime zero to last respawn).
    int reputation = 0; // Party reputation in this location, negative is good in MM7, positive is good in MM6.
    bool alertStatus = false; // Semantics is unclear.
};
