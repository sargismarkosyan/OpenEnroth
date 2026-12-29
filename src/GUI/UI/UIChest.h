#pragma once

#include "GUI/GUIWindow.h"

/**
 * @return                              Whether a chest is open with the paper doll next to it. Only in MM6.
 */
bool isPaperDollShownAtChest();

/**
 * Puts on or takes off an item, or shows and hides the rings, depending on where the mouse is.
 */
void clickPaperDollAtChest();

class GUIWindow_Chest : public GUIWindow {
 public:
    explicit GUIWindow_Chest(int chestId);
    virtual ~GUIWindow_Chest() {}

    virtual void Update() override;

    int chestId() const {
        return _chestId;
    }

 private:
    int _chestId = 0;
};
