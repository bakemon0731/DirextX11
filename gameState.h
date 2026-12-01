#pragma once

// ゲームの進行状態
enum class GamePhase : int
{
	Waiting = 0,
	Playing = 1,
	PlayerAwon = 2,
	PlayerBWon = 3,
	Draw = 4,
	TimeUp = 5
};

// ゲーム全体の状態
struct GameState
{
	GamePhase phase = GamePhase::Waiting;

	float remainingTime = 60.0f;

	// 0 = 未決定、1 = Player A、2 = Player B
	int winnerPlayerId = 0;

	bool enemyAlive = true;

	// Player A
	float playerAX = -2.0f;
	float playerAY = 0.0f;

	// Player B
	float playerBX = 2.0f;
	float playerBY = 0.0f;

	// Enemy
	float enemyX = 0.0f;
	float enemyY = 0.0f;
};