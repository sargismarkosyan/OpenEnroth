#include "GUI/UI/UISpellbook.h"

#include <memory>
#include <string>

#include "Engine/AssetsManager.h"
#include "Engine/Engine.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Graphics/Viewport.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Random/Random.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Spells/Spells.h"
#include "Engine/Spells/SpellEnumFunctions.h"
#include "Engine/Localization.h"
#include "Engine/Party.h"
#include "Engine/Timer.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIFont.h"

#include "Io/Mouse.h"

#include "Media/Audio/AudioPlayer.h"

static constexpr IndexedArray<const char *, MAGIC_SCHOOL_FIRST, MAGIC_SCHOOL_LAST> spellbook_texture_filename_suffices = {
    {MAGIC_SCHOOL_FIRE,   "f"},
    {MAGIC_SCHOOL_AIR,    "a"},
    {MAGIC_SCHOOL_WATER,  "w"},
    {MAGIC_SCHOOL_EARTH,  "e"},
    {MAGIC_SCHOOL_SPIRIT, "s"},
    {MAGIC_SCHOOL_MIND,   "m"},
    {MAGIC_SCHOOL_BODY,   "b"},
    {MAGIC_SCHOOL_LIGHT,  "l"},
    {MAGIC_SCHOOL_DARK,   "d"}
};

static constexpr IndexedArray<std::array<unsigned char, 12>, MAGIC_SCHOOL_FIRST, MAGIC_SCHOOL_LAST> pSpellbookSpellIndices = {{
    {MAGIC_SCHOOL_FIRE,     {0, 3, 1, 8, 11, 7, 4, 10, 6, 2, 5, 9}},
    {MAGIC_SCHOOL_AIR,      {0, 11, 2, 9, 6, 8, 5, 10, 3, 7, 1, 4}},
    {MAGIC_SCHOOL_WATER,    {0, 4, 8, 9, 1, 10, 3, 11, 7, 6, 2, 5}},
    {MAGIC_SCHOOL_EARTH,    {0, 7, 10, 8, 2, 11, 1, 5, 3, 6, 4, 9}},
    {MAGIC_SCHOOL_SPIRIT,   {0, 5, 10, 11, 7, 2, 8, 1, 4, 9, 3, 6}},
    {MAGIC_SCHOOL_MIND,     {0, 5, 9, 8, 3, 7, 6, 4, 1, 11, 2, 10}},
    {MAGIC_SCHOOL_BODY,     {0, 1, 6, 9, 3, 5, 8, 11, 7, 10, 4, 2}},
    {MAGIC_SCHOOL_LIGHT,    {0, 1, 10, 11, 9, 4, 3, 6, 5, 7, 8, 2}},
    {MAGIC_SCHOOL_DARK,     {0, 9, 3, 7, 1, 5, 2, 10, 11, 8, 6, 4}}
}};

static constexpr IndexedArray<const char *, MAGIC_SCHOOL_FIRST, MAGIC_SCHOOL_LAST> texNames = {
    {MAGIC_SCHOOL_FIRE,   "SBFB00"},
    {MAGIC_SCHOOL_AIR,    "SBAB00"},
    {MAGIC_SCHOOL_WATER,  "SBWB00"},
    {MAGIC_SCHOOL_EARTH,  "SBEB00"},
    {MAGIC_SCHOOL_SPIRIT, "SBSB00"},
    {MAGIC_SCHOOL_MIND,   "SBMB00"},
    {MAGIC_SCHOOL_BODY,   "SBBB00"},
    {MAGIC_SCHOOL_LIGHT,  "SBLB00"},
    {MAGIC_SCHOOL_DARK,   "SBDB00"}
};

static constexpr IndexedArray<std::array<int, 2>, MAGIC_SCHOOL_FIRST, MAGIC_SCHOOL_LAST> texture_tab_coord1 = {{
    {MAGIC_SCHOOL_FIRE,     {406, 9}},
    {MAGIC_SCHOOL_AIR,      {406, 46}},
    {MAGIC_SCHOOL_WATER,    {406, 84}},
    {MAGIC_SCHOOL_EARTH,    {406, 121}},
    {MAGIC_SCHOOL_SPIRIT,   {407, 158}},
    {MAGIC_SCHOOL_MIND,     {405, 196}},
    {MAGIC_SCHOOL_BODY,     {405, 234}},
    {MAGIC_SCHOOL_LIGHT,    {405, 272}},
    {MAGIC_SCHOOL_DARK,     {405, 309}}
}};

static constexpr IndexedArray<std::array<int, 2>, MAGIC_SCHOOL_FIRST, MAGIC_SCHOOL_LAST> texture_tab_coord0 = {{
    {MAGIC_SCHOOL_FIRE,     {415, 10}},
    {MAGIC_SCHOOL_AIR,      {415, 46}},
    {MAGIC_SCHOOL_WATER,    {415, 83}},
    {MAGIC_SCHOOL_EARTH,    {415, 121}},
    {MAGIC_SCHOOL_SPIRIT,   {415, 158}},
    {MAGIC_SCHOOL_MIND,     {416, 196}},
    {MAGIC_SCHOOL_BODY,     {416, 234}},
    {MAGIC_SCHOOL_LIGHT,    {416, 271}},
    {MAGIC_SCHOOL_DARK,     {416, 307}}
}};

static constexpr IndexedArray<const char *, MAGIC_SCHOOL_FIRST, MAGIC_SCHOOL_LAST> mm6IconPrefixes = {
    {MAGIC_SCHOOL_FIRE,   "fire"},
    {MAGIC_SCHOOL_AIR,    "air"},
    {MAGIC_SCHOOL_WATER,  "wtr"},
    {MAGIC_SCHOOL_EARTH,  "earth"},
    {MAGIC_SCHOOL_SPIRIT, "sprt"},
    {MAGIC_SCHOOL_MIND,   "mind"},
    {MAGIC_SCHOOL_BODY,   "body"},
    {MAGIC_SCHOOL_LIGHT,  "lite"},
    {MAGIC_SCHOOL_DARK,   "dark"}
};

/** Places of the pictures on each page, the first one is the picture of the school. */
static constexpr IndexedArray<std::array<Pointi, 12>, MAGIC_SCHOOL_FIRST, MAGIC_SCHOOL_LAST> mm6IconPositions = {{
    {MAGIC_SCHOOL_FIRE,   {{{48, 18}, {198, 32}, {313, 32}, {68, 107}, {183, 107}, {328, 107}, {68, 182}, {198, 182}, {312, 182}, {56, 254}, {198, 257}, {328, 257}}}},
    {MAGIC_SCHOOL_AIR,    {{{48, 18}, {198, 32}, {328, 31}, {67, 104}, {198, 103}, {328, 107}, {68, 182}, {185, 182}, {300, 182}, {66, 255}, {181, 252}, {328, 255}}}},
    {MAGIC_SCHOOL_WATER,  {{{48, 18}, {197, 32}, {297, 31}, {64, 107}, {193, 105}, {325, 107}, {50, 182}, {194, 182}, {325, 182}, {68, 257}, {188, 257}, {325, 253}}}},
    {MAGIC_SCHOOL_EARTH,  {{{48, 18}, {198, 31}, {302, 32}, {46, 104}, {162, 104}, {328, 107}, {58, 182}, {198, 181}, {327, 182}, {68, 256}, {197, 257}, {308, 257}}}},
    {MAGIC_SCHOOL_SPIRIT, {{{48, 18}, {195, 27}, {328, 32}, {64, 103}, {198, 107}, {328, 107}, {68, 180}, {198, 182}, {328, 182}, {68, 257}, {181, 253}, {328, 257}}}},
    {MAGIC_SCHOOL_MIND,   {{{48, 18}, {198, 32}, {328, 32}, {68, 107}, {186, 106}, {328, 107}, {68, 182}, {180, 182}, {315, 179}, {68, 257}, {197, 258}, {316, 257}}}},
    {MAGIC_SCHOOL_BODY,   {{{48, 18}, {191, 31}, {328, 32}, {68, 107}, {198, 107}, {328, 107}, {68, 182}, {195, 179}, {315, 182}, {68, 257}, {197, 257}, {315, 250}}}},
    {MAGIC_SCHOOL_LIGHT,  {{{48, 18}, {193, 32}, {321, 32}, {68, 107}, {198, 107}, {322, 107}, {61, 180}, {188, 182}, {327, 182}, {68, 257}, {198, 257}, {328, 257}}}},
    {MAGIC_SCHOOL_DARK,   {{{48, 18}, {198, 32}, {314, 32}, {61, 107}, {183, 107}, {328, 107}, {68, 182}, {195, 182}, {324, 182}, {48, 255}, {188, 257}, {328, 257}}}}
}};

SpellId spellbookSelectedSpell;

std::string mm6SpellIconName(SpellId spell) {
    return fmt::format("{}{:03}", mm6IconPrefixes[magicSchoolForSpell(spell)], spellIndexInMagicSchool(spell) + 1);
}

GUIWindow_Spellbook::GUIWindow_Spellbook() : GUIWindow(WINDOW_SPELL_BOOK, {0, 0}, render->GetRenderDimensions()) {
    current_screen_type = SCREEN_SPELL_BOOK;
    gameTimer->setPaused(true);

    initializeTextures();
    openSpellbook();

    // Sound 48 is absent in MM7
    pAudioPlayer->playUISound(SOUND_48);
}

void GUIWindow_Spellbook::openSpellbookPage(MagicSchool page) {
    onCloseSpellBookPage();
    pParty->activeCharacter().lastOpenedSpellbookPage = page;
    openSpellbook();
    pAudioPlayer->playUISound(vrng->randomBool() ? SOUND_TurnPage2 : SOUND_TurnPage1);
}

void GUIWindow_Spellbook::openSpellbook() {
    if (engine->resources()->isMm6()) {
        openMm6Page();
        return;
    }

    int pageSpells = 0;
    const Character &player = pParty->activeCharacter();

    loadSpellbook();

    MagicSchool chapter = player.lastOpenedSpellbookPage;
    for (SpellId spell : spellsForMagicSchool(chapter)) {
        if (!player.bHaveSpell[spell] && !engine->config->debug.AllMagic.value())
            continue;

        int index = spellIndexInMagicSchool(spell);
        CreateButton(fmt::format("SpellBook_Spell{}", index),
                     {pViewport.x + pIconPos[chapter][pSpellbookSpellIndices[chapter][index + 1]].Xpos,
                     pViewport.y + pIconPos[chapter][pSpellbookSpellIndices[chapter][index + 1]].Ypos},
                     SBPageSSpellsTextureList[index + 1]->size(), BUTTON_TYPE_NORMAL, UIMSG_Spellbook_ShowHightlightedSpellInfo,
                     UIMSG_SelectSpell, std::to_underlying(spell));
        pageSpells++;
    }

    CreateButton({0, 0}, {0, 0}, BUTTON_TYPE_NORMAL, 0, UIMSG_SpellBook_PressTab, 0, INPUT_ACTION_NEXT_CHAR);
    setKeyboardControlGroup(pageSpells, true, 0, 0);

    static constexpr IndexedArray<Pointi, MAGIC_SCHOOL_FIRST, MAGIC_SCHOOL_LAST> buttonPositions = {
        {MAGIC_SCHOOL_FIRE,     {399, 10}},
        {MAGIC_SCHOOL_AIR,      {399, 46}},
        {MAGIC_SCHOOL_WATER,    {399, 83}},
        {MAGIC_SCHOOL_EARTH,    {399, 121}},
        {MAGIC_SCHOOL_SPIRIT,   {399, 158}},
        {MAGIC_SCHOOL_MIND,     {400, 196}},
        {MAGIC_SCHOOL_BODY,     {400, 234}},
        {MAGIC_SCHOOL_LIGHT,    {400, 271}},
        {MAGIC_SCHOOL_DARK,     {400, 307}},
    };

    for (MagicSchool school : allMagicSchools())
        if (player.pActiveSkills[skillForMagicSchool(school)] || engine->config->debug.AllMagic.value())
            CreateButton(fmt::format("SpellBook_School{}", std::to_underlying(school)), buttonPositions[school],
                         {50, 36}, BUTTON_TYPE_NORMAL, 0, UIMSG_OpenSpellbookPage, std::to_underlying(school), INPUT_ACTION_INVALID,
                         localization->spellSchoolName(school));

    pBtn_InstallRemoveSpell = CreateButton({476, 450}, ui_spellbook_btn_quckspell->size(), BUTTON_TYPE_NORMAL, UIMSG_HintSelectRemoveQuickSpellBtn,
                                           UIMSG_ClickInstallRemoveQuickSpellBtn, 0, INPUT_ACTION_INVALID, "", {ui_spellbook_btn_quckspell_click});
    pBtn_CloseBook = CreateButton({561, 450}, ui_spellbook_btn_close->size(), BUTTON_TYPE_NORMAL, 0, UIMSG_Escape, 0, INPUT_ACTION_INVALID,
                                  localization->str(LSTR_EXIT_DIALOGUE), {ui_spellbook_btn_close_click});
}

void GUIWindow_Spellbook::Update() {
    if (engine->resources()->isMm6()) {
        drawMm6Page();
        return;
    }

    const Character &player = pParty->activeCharacter();
    int pX_coord, pY_coord;

    drawCurrentSchoolBackground();

    for (MagicSchool page : allMagicSchools()) {
        Skill skill = skillForMagicSchool(page);

        if (player.pActiveSkills[skill] || engine->config->debug.AllMagic.value()) {
            std::shared_ptr<GraphicsImage> pPageTexture = ui_spellbook_school_tabs[page][0];
            if (player.lastOpenedSpellbookPage == page) {
                pPageTexture = ui_spellbook_school_tabs[page][1];
                pX_coord = texture_tab_coord1[page][0];
                pY_coord = texture_tab_coord1[page][1];
            } else {
                pPageTexture = ui_spellbook_school_tabs[page][0];
                pX_coord = texture_tab_coord0[page][0];
                pY_coord = texture_tab_coord0[page][1];
            }
            render->DrawQuad2D(pPageTexture, {pX_coord, pY_coord});

            Pointi mousePos = mouse->position();

            for (SpellId spell : spellsForMagicSchool(player.lastOpenedSpellbookPage)) {
                int index = spellIndexInMagicSchool(spell);
                if (player.bHaveSpell[spell] || engine->config->debug.AllMagic.value()) {
                    // this should check if player knows spell
                    if (SBPageSSpellsTextureList[index + 1]) {
                        std::shared_ptr<GraphicsImage> pTexture = spellbookSelectedSpell == spell ? SBPageCSpellsTextureList[index + 1] : SBPageSSpellsTextureList[index + 1];
                        if (pTexture) {
                            SpellBookIconPos &iconPos = pIconPos[player.lastOpenedSpellbookPage][pSpellbookSpellIndices[player.lastOpenedSpellbookPage][index + 1]];

                            pX_coord = pViewport.x + iconPos.Xpos;
                            pY_coord = pViewport.y + iconPos.Ypos;

                            Recti iconRect = Recti(pX_coord, pY_coord, pTexture->width(), pTexture->height());
                            if (iconRect.contains(mousePos)) { // mouseover highlight
                                if (SBPageCSpellsTextureList[index + 1])
                                    render->DrawQuad2D(SBPageCSpellsTextureList[index + 1], {pX_coord, pY_coord});
                            } else {
                                render->DrawQuad2D(pTexture, {pX_coord, pY_coord});
                            }
                        }
                    }
                }
            }
        }
    }
}

GUIWindow_Spellbook::~GUIWindow_Spellbook() {
    onCloseSpellBookPage();
    onCloseSpellBook();
}

void GUIWindow_Spellbook::loadSpellbook() {
    MagicSchool page = pParty->activeCharacter().lastOpenedSpellbookPage;
    if (pParty->activeCharacter().uQuickSpell != SPELL_NONE && magicSchoolForSpell(pParty->activeCharacter().uQuickSpell) == page) {
        spellbookSelectedSpell = pParty->activeCharacter().uQuickSpell;
    } else {
        spellbookSelectedSpell = SPELL_NONE;
    }

    for (SpellId spell : spellsForMagicSchool(page)) {
        if (pParty->activeCharacter().bHaveSpell[spell] || engine->config->debug.AllMagic.value()) {
            int index = spellIndexInMagicSchool(spell);
            std::string pContainer;

            pContainer = fmt::format("SB{}S{:02}", spellbook_texture_filename_suffices[page], pSpellbookSpellIndices[page][index + 1]);
            SBPageSSpellsTextureList[index + 1] = assets->getIcon(pContainer);

            pContainer = fmt::format("SB{}C{:02}", spellbook_texture_filename_suffices[page], pSpellbookSpellIndices[page][index + 1]);
            SBPageCSpellsTextureList[index + 1] = assets->getIcon(pContainer);
        }
    }
}

void GUIWindow_Spellbook::drawCurrentSchoolBackground() {
    MagicSchool page = MAGIC_SCHOOL_FIRE;
    if (pParty->hasActiveCharacter())
        page = pParty->activeCharacter().lastOpenedSpellbookPage;
    render->DrawQuad2D(ui_spellbook_school_backgrounds[page], {8, 8});

    render->DrawQuad2D(ui_spellbook_btn_quckspell, {476, 450});
    render->DrawQuad2D(ui_spellbook_btn_close, {561, 450});
}

void GUIWindow_Spellbook::initializeTextures() {
    pAudioPlayer->playUISound(SOUND_openbook);

    if (engine->resources()->isMm6()) {
        ui_spellbook_btn_close = assets->getIcon("tabexit");
        ui_spellbook_btn_quckspell = assets->getIcon("tabspell");
        ui_spellbook_school_backgrounds.fill(assets->getIcon("book"));
        for (MagicSchool page : allMagicSchools())
            for (int i = 0; i < 2; i++)
                ui_spellbook_school_tabs[page][i] = assets->getIcon(fmt::format("tab{}{}", std::to_underlying(page) + 1, i ? 'b' : 'a'));
        if (!assets->pFontBookLloyds)
            assets->pFontBookLloyds = GUIFont::LoadFont("spell.fnt");
        return;
    }

    ui_spellbook_btn_close = assets->getIcon("ib-m5-u");
    ui_spellbook_btn_close_click = assets->getIcon("ib-m5-d");
    ui_spellbook_btn_quckspell = assets->getIcon("ib-m6-u");
    ui_spellbook_btn_quckspell_click = assets->getIcon("ib-m6-d");

    for (MagicSchool page : allMagicSchools()) {
        ui_spellbook_school_backgrounds[page] = assets->getIcon(texNames[page]);
        ui_spellbook_school_tabs[page][0] = assets->getIcon(fmt::format("tab{}a", std::to_underlying(page) + 1));
        ui_spellbook_school_tabs[page][1] = assets->getIcon(fmt::format("tab{}b", std::to_underlying(page) + 1));
    }
}

void GUIWindow_Spellbook::onCloseSpellBook() {
    pAudioPlayer->playUISound(SOUND_closebook);
}

void GUIWindow_Spellbook::onCloseSpellBookPage() {
    SBPageCSpellsTextureList.fill(nullptr);
    SBPageSSpellsTextureList.fill(nullptr);

    DeleteButtons();
}

void GUIWindow_Spellbook::openMm6Page() {
    const Character &character = pParty->activeCharacter();
    MagicSchool page = character.lastOpenedSpellbookPage;
    spellbookSelectedSpell = SPELL_NONE;
    frameRect.w = 468; // Leaves the buttons in the frame clickable.

    int spellCount = 0;
    SBPageSSpellsTextureList[0] = assets->getIcon(fmt::format("{}000", mm6IconPrefixes[page]));
    for (SpellId spell : spellsForMagicSchool(page)) {
        if (!character.bHaveSpell[spell] && !engine->config->debug.AllMagic.value())
            continue;

        int index = spellIndexInMagicSchool(spell) + 1;
        SBPageSSpellsTextureList[index] = assets->getIcon(mm6SpellIconName(spell));
        CreateButton(fmt::format("SpellBook_Spell{}", index - 1), mm6IconPositions[page][index], {100, 60}, BUTTON_TYPE_NORMAL,
                     UIMSG_Spellbook_ShowHightlightedSpellInfo, UIMSG_SelectSpell, std::to_underlying(spell));
        spellCount++;
    }
    CreateButton({0, 0}, {0, 0}, BUTTON_TYPE_NORMAL, 0, UIMSG_SpellBook_PressTab, 0, INPUT_ACTION_NEXT_CHAR);
    setKeyboardControlGroup(spellCount, true, 0, 0);

    for (MagicSchool school : allMagicSchools())
        if (character.pActiveSkills[skillForMagicSchool(school)] || engine->config->debug.AllMagic.value())
            CreateButton(fmt::format("SpellBook_School{}", std::to_underlying(school)), {410, 13 + 35 * std::to_underlying(school)}, {50, 34},
                         BUTTON_TYPE_NORMAL, 0, UIMSG_OpenSpellbookPage, std::to_underlying(school), INPUT_ACTION_INVALID, localization->spellSchoolName(school));

    CreateButton("SpellBook_SetQuickSpell", {301, 332}, {55, 17}, BUTTON_TYPE_NORMAL,
                 UIMSG_HintSelectRemoveQuickSpellBtn, UIMSG_ClickInstallRemoveQuickSpellBtn, MM6_SPELLBOOK_QUICK_SPELL);
    if (engine->resources()->iconSize("gf-aspell"))
        CreateButton("SpellBook_SetAttackSpell", {242, 332}, {55, 17}, BUTTON_TYPE_NORMAL,
                     UIMSG_HintSelectRemoveQuickSpellBtn, UIMSG_ClickInstallRemoveQuickSpellBtn, MM6_SPELLBOOK_ATTACK_SPELL);
    CreateButton("SpellBook_RemoveQuickSpell", mm6IconPositions[page][0], {126, 82}, BUTTON_TYPE_NORMAL,
                 UIMSG_HintSelectRemoveQuickSpellBtn, UIMSG_ClickInstallRemoveQuickSpellBtn, MM6_SPELLBOOK_NO_QUICK_SPELL);
    CreateButton({360, 332}, {55, 17}, BUTTON_TYPE_NORMAL, 0, UIMSG_Escape, 0, INPUT_ACTION_INVALID, localization->str(LSTR_EXIT_DIALOGUE));
}

void GUIWindow_Spellbook::drawMm6Page() {
    static constexpr std::array<int, 3> nameColumns = {52, 182, 313};
    static constexpr std::array<int, 4> nameRows = {84, 159, 235, 309};

    const Character &character = pParty->activeCharacter();
    MagicSchool page = character.lastOpenedSpellbookPage;

    render->DrawQuad2D(ui_spellbook_school_backgrounds[page], {8, 8});
    render->DrawQuad2D(assets->getIcon("pagemask"), {8, 8});
    render->DrawQuad2D(ui_spellbook_btn_quckspell, {301, 332});
    if (engine->resources()->iconSize("gf-aspell"))
        render->DrawQuad2D(assets->getIcon("gf-aspell"), {242, 332});
    render->DrawQuad2D(ui_spellbook_btn_close, {360, 332});
    render->DrawQuad2D(SBPageSSpellsTextureList[0], mm6IconPositions[page][0]);

    for (SpellId spell : spellsForMagicSchool(page)) {
        int index = spellIndexInMagicSchool(spell) + 1;
        if (!SBPageSSpellsTextureList[index])
            continue;

        bool isAssigned = spell == character.uQuickSpell || spell == character.attackSpell;
        Color color = spell == spellbookSelectedSpell ? (isAssigned ? Color(235, 15, 255) : Color(255, 15, 15)) : isAssigned ? Color(15, 15, 255) : colorTable.Black;
        render->DrawQuad2D(SBPageSSpellsTextureList[index], mm6IconPositions[page][index]);
        DrawTitleText(assets->pFontBookLloyds.get(), 0, 0, color, pSpellStats->pInfos[spell].name, index <= 8 ? 5 : 7,
                      Recti(nameColumns[index % 3], nameRows[index / 3], 100, 344));
    }

    for (MagicSchool school : allMagicSchools())
        if (character.pActiveSkills[skillForMagicSchool(school)] || engine->config->debug.AllMagic.value())
            render->DrawQuad2D(ui_spellbook_school_tabs[school][school == page], {school == page ? 414 : 421, 13 + 35 * std::to_underlying(school)});
}
