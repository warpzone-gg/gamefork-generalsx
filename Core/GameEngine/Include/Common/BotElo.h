// Warpzone: Elo for the skirmish AI levels and the player's skirmish rating.
// The level ratings come from headless AI-vs-AI matches (scripts/warpzone/bot-ladder.py
// writes Common/BotRatings.h); the player's rating moves after every skirmish against them.
#pragma once

#include <cmath>
#include "Common/BotRatings.h"
#include "GameNetwork/GameInfo.h"

/// Elo of an AI slot state (SLOT_EASY_AI, SLOT_MED_AI, SLOT_BRUTAL_AI), 0 for anything else.
inline Int botEloForSlotState(Int state)
{
	switch (state)
	{
	case SLOT_EASY_AI: return BOT_ELO_EASY;
	case SLOT_MED_AI: return BOT_ELO_MEDIUM;
	case SLOT_BRUTAL_AI: return BOT_ELO_HARD;
	default: return 0;
	}
}

/// The player's new rating after a skirmish. The player's side and the enemy side are each
/// rated as the sum of their members' strengths (10^(Elo/400)), so two Easy Armies count for
/// more than one. K is 40 for the first 20 rated games, 24 after.
inline Int botEloAfterSkirmish(Int rating, Int ratedGames, double alliedStrength, double enemyStrength, Bool won)
{
	if (enemyStrength <= 0.0)
		return rating;
	const double own = std::pow(10.0, rating / 400.0) + alliedStrength;
	const double expected = own / (own + enemyStrength);
	const double k = ratedGames < 20 ? 40.0 : 24.0;
	return rating + (Int)std::floor(k * ((won ? 1.0 : 0.0) - expected) + 0.5);
}

/// 10^(Elo/400) of a slot, for botEloAfterSkirmish.
inline double botStrengthForSlotState(Int state)
{
	const Int elo = botEloForSlotState(state);
	return elo > 0 ? std::pow(10.0, elo / 400.0) : 0.0;
}
