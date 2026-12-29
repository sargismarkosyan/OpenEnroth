#pragma once

#include <array>
#include <memory>
#include <string>

#include "Engine/Spells/SpellEnums.h"

#include "GUI/GUIWindow.h"

/** What a button of the MM6 spell book does, parameter of `UIMSG_ClickInstallRemoveQuickSpellBtn`. */
enum Mm6SpellbookButton {
    MM6_SPELLBOOK_QUICK_SPELL = 0,
    MM6_SPELLBOOK_NO_QUICK_SPELL = 1,
    MM6_SPELLBOOK_ATTACK_SPELL = 2, // From GrayFace's patch.
};

class GUIWindow_Spellbook : public GUIWindow {
 public:
    GUIWindow_Spellbook();
    virtual ~GUIWindow_Spellbook();

    virtual void Update() override;

    void openSpellbookPage(MagicSchool page);

 protected:
    void loadSpellbook();
    void openSpellbook();
    void initializeTextures();
    void drawCurrentSchoolBackground();
    void onCloseSpellBook();
    void onCloseSpellBookPage();
    void openMm6Page();
    void drawMm6Page();

    std::shared_ptr<GraphicsImage> ui_spellbook_btn_quckspell;
    std::shared_ptr<GraphicsImage> ui_spellbook_btn_quckspell_click;
    std::shared_ptr<GraphicsImage> ui_spellbook_btn_close;
    std::shared_ptr<GraphicsImage> ui_spellbook_btn_close_click;

    IndexedArray<std::shared_ptr<GraphicsImage>, MAGIC_SCHOOL_FIRST, MAGIC_SCHOOL_LAST> ui_spellbook_school_backgrounds;
    IndexedArray<std::array<std::shared_ptr<GraphicsImage>, 2>, MAGIC_SCHOOL_FIRST, MAGIC_SCHOOL_LAST> ui_spellbook_school_tabs;

    std::array<std::shared_ptr<GraphicsImage>, 12> SBPageCSpellsTextureList;
    std::array<std::shared_ptr<GraphicsImage>, 12> SBPageSSpellsTextureList;
};

extern SpellId spellbookSelectedSpell;

/**
 * @param spell                         Regular spell.
 * @return                              Name of the spell's picture in MM6.
 */
std::string mm6SpellIconName(SpellId spell);
