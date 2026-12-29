#pragma once

#include <string>
#include <vector>

#include "Engine/ArenaEnums.h"
#include "Engine/GUIDialogues.h"
#include "Engine/Tables/NPCTable.h"

std::string npcDialogueOptionString(DialogueId topic, NPCData *npcData);

std::vector<DialogueId> prepareScriptedNPCDialogueTopics(NPCData *npcData);

DialogueId handleScriptedNPCTopicSelection(DialogueId topic, NPCData *npcData);
std::vector<DialogueId> listNPCDialogueOptions(DialogueId topic);

void selectSpecialNPCTopicSelection(DialogueId topic, NPCData* npcData);

/**
 * Pays the reward if the party has won the fight, or sends it back into the arena if monsters are still alive.
 *
 * @return                              What the master of the arena says.
 */
DialogueId arenaMainDialogue();

/**
 * Puts the party into the arena and summons its opponents.
 *
 * @param level                         Difficulty of the fight.
 */
void prepareArenaFight(ArenaLevel level);

extern int gold_transaction_amount;
