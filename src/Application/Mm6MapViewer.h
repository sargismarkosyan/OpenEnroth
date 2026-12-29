#pragma once

#include <string>
#include <string_view>

/**
 * Lets the player walk around in an MM6 outdoor map. People and monsters are there, but nobody
 * fights. There are no events and no game UI.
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
    void loadActors();

 private:
    std::string _mapName;
};
