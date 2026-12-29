#pragma once

#include <memory>
#include <string>
#include <vector>

#include "Engine/GUIDialogues.h"

#include "GUI/GUIWindow.h"

class Actor;
class GraphicsImage;
struct NPCData;

/**
 * Starts a new conversation. Has to be called before any of the functions below.
 */
void resetMm6Conversation();

/**
 * @return                              Whether the options of an offer are shown, like hiring or learning, and leaving
 *                                      it goes back to the other options.
 */
bool isMm6OfferOpen();

/**
 * @return                              How much gold a person asks for to talk to the party after all.
 */
int mm6BribePrice();

/**
 * @param npc                           Person that the party talks to.
 * @param isStranger                    Whether the person judges the party by its fame and reputation first, like people
 *                                      in the streets do.
 * @return                              What the party can say now.
 */
std::vector<DialogueId> mm6DialogueOptions(NPCData *npc, bool isStranger);

/**
 * @param option                        Option from `mm6DialogueOptions`.
 * @param npc                           Person that the party talks to.
 * @return                              Text of the option. For options that can't be chosen it says why.
 */
std::string mm6DialogueOptionString(DialogueId option, NPCData *npc);

/**
 * Says something to a person. The answer goes to `current_npc_text`.
 *
 * @param option                        Option from `mm6DialogueOptions`.
 * @param npc                           Person that the party talks to.
 */
void selectMm6DialogueOption(DialogueId option, NPCData *npc);

/**
 * Draws the texts of the options that `pDialogueWindow` has buttons for.
 *
 * @param npc                           Person that the party talks to.
 */
void drawMm6DialogueOptions(NPCData *npc);

/**
 * A conversation outside of houses.
 */
class GUIWindow_Mm6Dialogue : public GUIWindow {
 public:
    /**
     * @param npcId                     Id of the person, see `getNPCData`.
     * @param actor                     The person on the map, null if there is none.
     */
    GUIWindow_Mm6Dialogue(int npcId, Actor *actor);
    virtual ~GUIWindow_Mm6Dialogue();

    virtual void Update() override;

    void selectOption(DialogueId option);

 private:
    void createOptions();

 private:
    NPCData *_npc = nullptr;
    Actor *_actor = nullptr;
    bool _isStranger = false;
    std::shared_ptr<GraphicsImage> _background;
    std::shared_ptr<GraphicsImage> _portrait;
};
