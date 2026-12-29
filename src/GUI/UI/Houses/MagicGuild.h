#pragma once

#include <array>
#include <vector>

#include "GUI/UI/UIHouses.h"

class GUIWindow_MagicGuild : public GUIWindow_House {
 public:
    explicit GUIWindow_MagicGuild(HouseId houseId) : GUIWindow_House(houseId) {}
    virtual ~GUIWindow_MagicGuild() {}

    virtual void houseDialogueOptionSelected(DialogueId option) override;
    virtual void houseSpecificDialogue() override;
    virtual std::vector<DialogueId> listDialogueOptions() override;
    virtual void houseScreenClick() override;

 protected:
    /**
     * @offset 0x4BC8D5
     */
    void generateSpellBooksForGuild();

    void mainDialogue();
    void buyBooksDialogue();

 private:
    void generateSpellBooksMm6();
    [[nodiscard]] std::array<Item, 12> &stock() const;
};

/**
 * @param houseId                       House in MM6.
 * @return                              Whether it's a guild, with or without magic.
 */
bool isGuildMm6(HouseId houseId);

/**
 * @param houseId                       Magic guild.
 * @return                              Index of the guild's books and restock time in `Party`.
 */
HouseId guildStockId(HouseId houseId);

/**
 * @param character                     Character to check.
 * @param houseId                       Magic guild. In MM6 also a mercenary or thieves guild.
 * @return                              Whether the character may use the guild.
 */
bool isGuildMember(const Character &character, HouseId houseId);
