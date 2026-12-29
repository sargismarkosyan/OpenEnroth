#pragma once

#include <memory>

class GraphicsImage;

void GameOver_Setup();

/**
 * @param isWon                         Whether the party has won. MM6 also has a picture for a lost game.
 * @return                              The last picture of the game, with the score if the party has won.
 */
std::unique_ptr<GraphicsImage> CreateWinnerCertificate(bool isWon);
