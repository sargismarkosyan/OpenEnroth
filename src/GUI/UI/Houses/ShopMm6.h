#pragma once

#include <array>
#include <vector>

#include "GUI/UI/Houses/Shops.h"

/**
 * MM6 shop that sells weapons, armor, magic items, or a bit of everything. What it stocks, where the goods are and what
 * the menu offers follows MM6.exe.
 */
class GUIWindow_Mm6Shop : public GUIWindow_Shop {
 public:
    explicit GUIWindow_Mm6Shop(HouseId houseId);

    virtual void houseScreenClick() override;
    virtual std::vector<DialogueId> listDialogueOptions() override;
    virtual void updateDialogueOnEscape() override;
    virtual void playHouseGoodbyeSpeech() override;

    /**
     * @param pos                       Position on the screen.
     * @return                          Item for sale at that position, or `nullptr` if there is none.
     */
    [[nodiscard]] Item *itemAt(Pointi pos);

 protected:
    virtual int itemAmount() const override;

 private:
    virtual void mainDialogue() override;
    virtual void shopWaresDialogue(bool isSpecial) override;
    virtual void generateShopItems(bool isSpecial) override;
    virtual std::vector<DialogueId> listShopLearnableSkills() override;

    [[nodiscard]] std::array<Item, 12> &stock(bool isSpecial);
    [[nodiscard]] Recti itemRect(int index) const;
};
