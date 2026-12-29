#pragma once

#include <array>
#include <memory>

#include "GUI/GUIWindow.h"

class GraphicsImage;

/**
 * Adds buttons for the portraits and the health and mana bars, at their places in MM6.
 *
 * @param window                        Window to add the buttons to.
 */
void createMm6CharacterButtons(GUIWindow *window);

/**
 * Draws the ring around the active portrait.
 *
 * @param centerX                       Center of the ring.
 * @param bottom                        First row below the ring.
 */
void drawMm6SelectionRing(int centerX, int bottom);

/**
 * Shows the health of a monster on the sword icon of the shooter mode for a moment.
 *
 * @param actorId                       Monster that the party hit.
 */
void showShooterTargetMm6(int actorId);

/**
 * The frame around the game view in MM6, with the portraits, the minimap and the buttons.
 */
class GUIWindow_Mm6Game : public GUIWindow {
 public:
    GUIWindow_Mm6Game();

    virtual void Update() override;

 private:
    void drawFrame();
    void drawHirelings();
    void drawCharacter(int index);
    void drawShooterTarget();

 private:
    std::array<std::shared_ptr<GraphicsImage>, 4> _minimapFrames; // Dusk, day, dawn, night.
    std::shared_ptr<GraphicsImage> _border1;
    std::shared_ptr<GraphicsImage> _border2;
    std::shared_ptr<GraphicsImage> _border3;
    std::shared_ptr<GraphicsImage> _border4;
    std::shared_ptr<GraphicsImage> _border5;
    std::shared_ptr<GraphicsImage> _border6;
    std::shared_ptr<GraphicsImage> _previousHirelingArrow;
    std::shared_ptr<GraphicsImage> _nextHirelingArrow;
};
