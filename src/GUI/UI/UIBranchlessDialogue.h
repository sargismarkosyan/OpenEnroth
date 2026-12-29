#pragma once

#include <array>
#include <optional>
#include <string>

#include "Engine/Evt/EvtContinuation.h"
#include "Engine/Evt/EvtEnums.h"

#include "GUI/GUIWindow.h"

/**
 * A question that the player answers by typing.
 */
struct EvtQuestion {
    std::string text;
    std::array<std::string, 2> answers; // Either one is right.
    int rightStep = 0; // Step the event resumes from after a right answer.
};

class GUIWindow_BranchlessDialogue : public GUIWindow {
 public:
    GUIWindow_BranchlessDialogue(EvtOpcode opcode, std::optional<EvtContinuation> continuation, EvtQuestion question = {});
    virtual ~GUIWindow_BranchlessDialogue();

    virtual void Update() override;

    EvtOpcode opcode() const {
        return _opcode;
    }

    [[nodiscard]] std::optional<EvtContinuation> continuation() const {
        return _continuation;
    }

    [[nodiscard]] const EvtQuestion &question() const {
        return _question;
    }

    /**
     * @return                          Whether the player confirmed a right answer to the question. Case doesn't matter.
     */
    [[nodiscard]] bool isAnsweredRight() const;

 private:
    EvtOpcode _opcode = EVENT_Invalid;
    std::optional<EvtContinuation> _continuation;
    EvtQuestion _question;
};

/**
 * @param opcode                        Command that opens the dialogue, `EVENT_PressAnyKey`, or `EVENT_Invalid` for an NPC's catchphrase.
 * @param continuation                  Event paused on the dialogue, or none for a catchphrase.
 */
void startBranchlessDialogue(EvtOpcode opcode, std::optional<EvtContinuation> continuation);

/**
 * Shows the current message with a question below it.
 *
 * @param question                      Question to ask.
 * @param continuation                  Event paused on the question, with the step for a wrong answer.
 */
void startQuestionDialogue(EvtQuestion question, EvtContinuation continuation);

/**
 * Closes the dialogue, returns to the game screen and resumes the event paused on the dialogue, if there is one.
 */
void releaseBranchlessDialogue();
