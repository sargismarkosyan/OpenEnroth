#pragma once

#include <memory>

#include "GUI/GUIWindow.h"

class GraphicsImage;

enum class Mm6NewGameSegueChoice {
    SEGUE_BACK,
    SEGUE_CREATE_PARTY,
    SEGUE_QUICK_START,
};

bool PlayerCreation_Choose4Skills();
bool PartyCreationUI_Loop();
void initMm6DefaultParty();
Mm6NewGameSegueChoice Mm6NewGameSegueLoop();

class GUIWindow_PartyCreation : public GUIWindow {
 public:
    GUIWindow_PartyCreation();
    virtual ~GUIWindow_PartyCreation();

    virtual void Update() override;

 protected:
    std::shared_ptr<GraphicsImage> main_menu_background;
    std::unique_ptr<GUIFont> ui_partycreation_font;
};
