#pragma once

#include <memory>

#include "Engine/Objects/CharacterEnums.h"

#include "GUI/UI/UIBooks.h"

/**
 * Map of MM6's Town Portal, where a master picks the town.
 */
class GUIWindow_Mm6TownPortal : public GUIWindow_Book {
 public:
    /**
     * @param casterIndex               Character who casts the spell.
     * @param mana                      Mana to pay once a town is picked.
     */
    GUIWindow_Mm6TownPortal(int casterIndex, int mana);

    virtual void Update() override;

    void clickTown(int index);

 private:
    int _casterIndex;
    int _mana;
    std::shared_ptr<GraphicsImage> _map;
};

/**
 * Pages of MM6's Lloyd's Beacon, one to set a beacon and one to return to it.
 */
class GUIWindow_Mm6Beacons : public GUIWindow_Book {
 public:
    /**
     * @param casterIndex               Character who casts the spell.
     * @param level                     Skill level of the caster.
     * @param mastery                   Mastery of the caster.
     * @param mana                      Mana to pay once a beacon is picked.
     */
    GUIWindow_Mm6Beacons(int casterIndex, int level, Mastery mastery, int mana);

    virtual void Update() override;

    void flipPage(bool isRecalling);
    void clickBeacon(int index);

 private:
    void drawHint() const;

    int _casterIndex;
    int _level;
    Mastery _mastery;
    int _mana;
    int _beaconCount;
    bool _isRecalling = false;
    std::shared_ptr<GraphicsImage> _setPage;
    std::shared_ptr<GraphicsImage> _recallPage;
    std::shared_ptr<GraphicsImage> _border;
};

/**
 * Remembers the town of the current map, Town Portal takes experts back to it.
 */
void rememberTownMm6();

/**
 * Moves the party to the last town it visited.
 */
void teleportToLastTownMm6();
