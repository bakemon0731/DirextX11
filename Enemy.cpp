
#include "Enemy.h"

#include <cmath>
#include <algorithm>
#include <random>

using namespace DirectX;

namespace
{
    // フィールドの範囲
    constexpr float MIN_X = -2.5f;
    constexpr float MAX_X = 2.5f;
    constexpr float MIN_Y = -1.8f;
    constexpr float MAX_Y = 1.8f;

    // プレイヤーを検知する距離
    constexpr float ESCAPE_RADIUS = 1.5f;

    // 自由移動の影響力
    constexpr float WANDER_WEIGHT = 0.35f;

    // 逃走方向の影響力
    constexpr float FLEE_WEIGHT = 1.5f;

    // 壁から避け始める距離
    constexpr float BOUNDARY_MARGIN = 0.65f;

    // 壁から中央へ戻る力
    constexpr float BOUNDARY_WEIGHT = 4.0f;
}

// --------------------------------------------------------
// コンストラクタ
// --------------------------------------------------------
Enemy::Enemy()
    : m_posX(0.0f),
    m_posY(0.0f),
    m_speed(1.5f),
    m_wanderDirectionX(1.0f),
    m_wanderDirectionY(0.0f),
    m_wanderTimer(0.0f),
    m_randomEngine(std::random_device{}()),
    m_isAlive(true)
{
    ChooseNewWanderDirection();
}

Enemy::~Enemy()
{
}

// --------------------------------------------------------
// ランダムな自由移動方向を決定
// --------------------------------------------------------
void Enemy::ChooseNewWanderDirection()
{
    constexpr float TWO_PI = 6.2831853f;

    std::uniform_real_distribution<float> angleDistribution(
        0.0f,
        TWO_PI
    );

    float angle = angleDistribution(m_randomEngine);

    m_wanderDirectionX = std::cos(angle);
    m_wanderDirectionY = std::sin(angle);
}

// --------------------------------------------------------
// プレイヤーから逃げる力を計算
// --------------------------------------------------------
void Enemy::AddFleeForce(
    float playerX,
    float playerY,
    float& forceX,
    float& forceY
) const
{
    // プレイヤーから敵へ向かう差分
    float dx = m_posX - playerX;
    float dy = m_posY - playerY;

    float distance = std::sqrt(dx * dx + dy * dy);

    // 検知距離の外なら逃走力を加えない
    if (distance >= ESCAPE_RADIUS)
    {
        return;
    }

    // 完全に重なった場合は自由移動方向を利用する
    if (distance <= 0.0001f)
    {
        forceX += m_wanderDirectionX;
        forceY += m_wanderDirectionY;
        return;
    }

    // プレイヤーとの距離が近いほど逃走力を強くする
    float strength =
        (ESCAPE_RADIUS - distance) / ESCAPE_RADIUS;

    // 方向を正規化して逃走力に加算
    forceX += (dx / distance) * strength;
    forceY += (dy / distance) * strength;
}

// --------------------------------------------------------
// 敵AIの更新
// --------------------------------------------------------
void Enemy::Update(
    float deltaTime,
    float playerAX,
    float playerAY,
    float playerBX,
    float playerBY
)
{
    if (!m_isAlive || deltaTime <= 0.0f)
    {
        return;
    }

    // --------------------------------------------
    // 自由移動方向を一定時間ごとに変更
    // --------------------------------------------
    m_wanderTimer += deltaTime;

    if (m_wanderTimer >= 2.0f)
    {
        m_wanderTimer -= 2.0f;
        ChooseNewWanderDirection();
    }

    // --------------------------------------------
    // 自由移動の方向を設定
    // --------------------------------------------
    float directionX =
        m_wanderDirectionX * WANDER_WEIGHT;

    float directionY =
        m_wanderDirectionY * WANDER_WEIGHT;

    // --------------------------------------------
    // プレイヤーAから逃げる力を計算
    // --------------------------------------------
    float fleeForceX = 0.0f;
    float fleeForceY = 0.0f;

    AddFleeForce(
        playerAX,
        playerAY,
        fleeForceX,
        fleeForceY
    );

    // --------------------------------------------
    //  プレイヤーBから逃げる力を計算
    // --------------------------------------------
    AddFleeForce(
        playerBX,
        playerBY,
        fleeForceX,
        fleeForceY
    );

    // 2人から受けた逃走力を加算
    directionX += fleeForceX * FLEE_WEIGHT;
    directionY += fleeForceY * FLEE_WEIGHT;

    // --------------------------------------------
    // フィールドの壁から離れる力を計算
    // --------------------------------------------
    if (m_posX < MIN_X + BOUNDARY_MARGIN)
    {
        directionX +=
            ((MIN_X + BOUNDARY_MARGIN) - m_posX)
            / BOUNDARY_MARGIN * BOUNDARY_WEIGHT;
    }
    else if (m_posX > MAX_X - BOUNDARY_MARGIN)
    {
        directionX -=
            (m_posX - (MAX_X - BOUNDARY_MARGIN))
            / BOUNDARY_MARGIN * BOUNDARY_WEIGHT;
    }

    if (m_posY < MIN_Y + BOUNDARY_MARGIN)
    {
        directionY +=
            ((MIN_Y + BOUNDARY_MARGIN) - m_posY)
            / BOUNDARY_MARGIN * BOUNDARY_WEIGHT;
    }
    else if (m_posY > MAX_Y - BOUNDARY_MARGIN)
    {
        directionY -=
            (m_posY - (MAX_Y - BOUNDARY_MARGIN))
            / BOUNDARY_MARGIN * BOUNDARY_WEIGHT;
    }

    // --------------------------------------------
    // 最終的な移動方向を正規化
    // --------------------------------------------
    float directionLength = std::sqrt(
        directionX * directionX +
        directionY * directionY
    );

    if (directionLength > 0.0001f)
    {
        directionX /= directionLength;
        directionY /= directionLength;
    }
    else
    {
        directionX = m_wanderDirectionX;
        directionY = m_wanderDirectionY;
    }

    // --------------------------------------------
    //  敵を移動
    // --------------------------------------------
    m_posX += directionX * m_speed * deltaTime;
    m_posY += directionY * m_speed * deltaTime;

    // --------------------------------------------
    // フィールド外に出ないように制限
    // --------------------------------------------
    m_posX = std::clamp(m_posX, MIN_X, MAX_X);
    m_posY = std::clamp(m_posY, MIN_Y, MAX_Y);
}

// --------------------------------------------------------
// ワールド行列
// --------------------------------------------------------
XMMATRIX Enemy::GetWorldMatrix(float t)
{
    XMMATRIX mRotate =
        XMMatrixRotationRollPitchYaw(t, 0.0f, t);

    XMMATRIX mTranslate =
        XMMatrixTranslation(m_posX, m_posY, 0.0f);

    return mRotate * mTranslate;
}
