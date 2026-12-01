#pragma once

#include "GameState.h"

class Player;
class Enemy;

class GameSession
{
public:
	GameSession();

	// ゲーム開始
	void Start(float timeLimit);

	// ゲームリセット
	void Reset(float timeLimit);

	// ゲーム状態の更新
	void Update(
		float deltaTime,
		const Player& playerA,
		const Player& playerB,
		Enemy& enemy
	);

	// 現在のゲーム状態を取得
	const GameState& GetState() const;

private:
	// プレイヤーと敵の衝突判定
	bool IsColliding(
		const Player& player,
		const Enemy& enemy
	)const;

	GameState m_state;

	float m_timeLimit;
};