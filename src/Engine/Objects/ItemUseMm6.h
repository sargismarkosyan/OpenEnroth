#pragma once

class Character;

/**
 * Uses the item in the party's hand the way MM6 does.
 *
 * @param activeCharacter               Character who spends the time.
 * @param targetCharacter               Index of the character who gets the effect.
 *
 * @offset MM6.exe 0x459040
 */
void useItemMm6(Character *activeCharacter, int targetCharacter);
