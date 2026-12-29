#include <algorithm>
#include <cassert>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "UIBranchlessDialogue.h"

#include "Engine/Engine.h"
#include "Engine/AssetsManager.h"
#include "Engine/Evt/Processor.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Party.h"
#include "Engine/mm7_data.h"
#include "Engine/Graphics/Viewport.h"

#include "GUI/GUIFont.h"
#include "GUI/GUIMessageQueue.h"
#include "GUI/UI/UIHouses.h"
#include "GUI/UI/UIGame.h"

#include "Io/KeyboardInputHandler.h"

#include "Utility/String/Ascii.h"
#include "Utility/String/Transformations.h"

/**
 * @param text                          Text in the encoding of the game.
 * @return                              The text in lower case, with Russian letters too.
 */
static std::string lowerCase(std::string_view text) {
    std::string result = ascii::toLower(text);
    for (char &c : result)
        if (c >= '\xC0' && c <= '\xDF')
            c += 0x20;
    return result;
}

GUIWindow_BranchlessDialogue::GUIWindow_BranchlessDialogue(EvtOpcode opcode, std::optional<EvtContinuation> continuation, EvtQuestion question)
    : GUIWindow(WINDOW_GREETING_NPC, {0, 0}, render->GetRenderDimensions()), _opcode(opcode), _continuation(continuation), _question(std::move(question)) {
    prev_screen_type = current_screen_type;
    keyboardInputHandler->StartTextInput(TEXT_INPUT_TEXT, 15, this);
    current_screen_type = SCREEN_BRANCHLESS_NPC_DIALOG;

    CreateCharacterButtons();
}

GUIWindow_BranchlessDialogue::~GUIWindow_BranchlessDialogue() {
    current_screen_type = prev_screen_type;
    keyboardInputHandler->EndTextInput(this);
}

void GUIWindow_BranchlessDialogue::Update() {
    if (current_npc_text.length() > 0 && branchless_dialogue_str.empty())
        branchless_dialogue_str = current_npc_text;

    pGUIWindow_BranchlessDialogue->DrawDialoguePanel(branchless_dialogue_str);
    render->DrawQuad2D(game_ui_statusbar, {0, 352});

    if (_opcode == EVENT_InputString) {
        if (keyboard_input_status == WINDOW_INPUT_IN_PROGRESS) {
            GUIFont *font = assets->pFontLucida.get();
            std::string line = fmt::format("{} {}", _question.text, keyboardInputHandler->GetTextInput());
            DrawText(font, {13, 357}, colorTable.White, line, frameRect);
            DrawFlashingInputCursor(font->GetLineWidth(line) + 13, 357, font, frameRect);
        } else {
            engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 0, 0);
        }
        return;
    }

    // Close branchless dialog on any keypress
    if (!keyboardInputHandler->GetTextInput().empty()) {
        keyboardInputHandler->EndTextInput();
        engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 0, 0);
        return;
    }

    // Also close branchless dialog on enter
    if (pGUIWindow_BranchlessDialogue->keyboard_input_status != WINDOW_INPUT_IN_PROGRESS) {
        engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 0, 0);
        return;
    }
}

bool GUIWindow_BranchlessDialogue::isAnsweredRight() const {
    if (_opcode != EVENT_InputString || keyboard_input_status != WINDOW_INPUT_CONFIRMED)
        return false;

    std::string typed = lowerCase(trimRemoveQuotes(keyboardInputHandler->GetTextInput()));
    return std::ranges::any_of(_question.answers, [&](const std::string &answer) { return lowerCase(answer) == typed; });
}

static void openDialogue(EvtOpcode opcode, std::optional<EvtContinuation> continuation, EvtQuestion question) {
    if (!pGUIWindow_BranchlessDialogue) {
        animTimer->setPaused(true);
        gameTimer->setPaused(true);
        pGUIWindow_BranchlessDialogue = std::make_unique<GUIWindow_BranchlessDialogue>(opcode, continuation, std::move(question));
    }
}

void startBranchlessDialogue(EvtOpcode opcode, std::optional<EvtContinuation> continuation) {
    openDialogue(opcode, continuation, {});
}

void startQuestionDialogue(EvtQuestion question, EvtContinuation continuation) {
    openDialogue(EVENT_InputString, continuation, std::move(question));
}

void releaseBranchlessDialogue() {
    assert(pGUIWindow_BranchlessDialogue);
    std::optional<EvtContinuation> continuation = pGUIWindow_BranchlessDialogue->continuation();
    if (continuation && pGUIWindow_BranchlessDialogue->isAnsweredRight())
        continuation->step = pGUIWindow_BranchlessDialogue->question().rightStep;
    pGUIWindow_BranchlessDialogue.reset();
    DialogueEnding();
    current_screen_type = SCREEN_GAME;
    if (continuation)
        runEvent(continuation->context, continuation->step); // Can open another dialogue, so nothing may run after it.
}

