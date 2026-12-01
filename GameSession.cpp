#include "GameSession.h"

#include "Player.h"
#include "Enemy.h"

#include <algorithm>
#include <cmath>

GameSession::GameSession()
{
    Reset(60.0f);
}

// --------------------------------------------------------
// ゲーム開始
// --------------------------------------------------------
void GameSession::Start(float timeLimit)
{
    m_state.phase = GamePhase::Playing;

    m_timeLimit = timeLimit;
    m_state.remainingTime = timeLimit;

    m_state.winnerPlayerId = 0;
    m_state.enemyAlive = true;
}

// --------------------------------------------------------
// ゲームリセット
// --------------------------------------------------------
void GameSession::Reset(float timeLimit)
{
    m_timeLimit = timeLimit;

    m_state = GameState{};

    m_state.phase = GamePhase::Waiting;
    m_state.remainingTime = timeLimit;
    m_state.winnerPlayerId = 0;
    m_state.enemyAlive = true;
}

// --------------------------------------------------------
// 衝突判定
// --------------------------------------------------------
bool GameSession::IsColliding(
    const Player& player,
    const Enemy& enemy
) const
{
    // 1辺0.55のキューブ同士が接触する距離を基準にする
    constexpr float collisionRange = 0.55f;

    float dx = std::fabs(
        player.GetPosX() - enemy.GetPosX()
    );

    float dy = std::fabs(
        player.GetPosY() - enemy.GetPosY()
    );

    return dx < collisionRange &&
        dy < collisionRange;
}

// --------------------------------------------------------
// ゲーム状態の更新
// --------------------------------------------------------
void GameSession::Update(
    float deltaTime,
    const Player& playerA,
    const Player& playerB,
    Enemy& enemy
)
{
    // プレイヤーの座標を保存
    m_state.playerAX = playerA.GetPosX();
    m_state.playerAY = playerA.GetPosY();

    m_state.playerBX = playerB.GetPosX();
    m_state.playerBY = playerB.GetPosY();

    // 敵の座標を保存
    m_state.enemyX = enemy.GetPosX();
    m_state.enemyY = enemy.GetPosY();

    // ゲーム中でなければゲーム進行を更新しない
    if (m_state.phase != GamePhase::Playing)
    {
        m_state.enemyAlive = enemy.IsAlive();
        return;
    }

    // 敵が生存している場合だけ衝突判定
    if (enemy.IsAlive())
    {
        bool hitA = IsColliding(playerA, enemy);
        bool hitB = IsColliding(playerB, enemy);

        // 2人同時に接触した場合
        if (hitA && hitB)
        {
            m_state.phase = GamePhase::Draw;
            m_state.winnerPlayerId = 0;

            enemy.Destroy();
        }
        // Player Aが接触
        else if (hitA)
        {
            m_state.phase = GamePhase::PlayerAwon;
            m_state.winnerPlayerId = 1;

            enemy.Destroy();
        }
        // Player Bが接触
        else if (hitB)
        {
            m_state.phase = GamePhase::PlayerBWon;
            m_state.winnerPlayerId = 2;

            enemy.Destroy();
        }
    }

    // まだ勝敗が決まっていない場合は時間を進める
    if (m_state.phase == GamePhase::Playing)
    {
        m_state.remainingTime -=
            std::max(deltaTime, 0.0f);

        if (m_state.remainingTime <= 0.0f)
        {
            m_state.remainingTime = 0.0f;

            m_state.phase = GamePhase::TimeUp;
            m_state.winnerPlayerId = 0;
        }
    }

    m_state.enemyAlive = enemy.IsAlive();

    // 最終座標を保存
    m_state.playerAX = playerA.GetPosX();
    m_state.playerAY = playerA.GetPosY();

    m_state.playerBX = playerB.GetPosX();
    m_state.playerBY = playerB.GetPosY();

    m_state.enemyX = enemy.GetPosX();
    m_state.enemyY = enemy.GetPosY();
}

// --------------------------------------------------------
// 現在の状態を取得
// --------------------------------------------------------
const GameState& GameSession::GetState() const
{
    return m_state;
}