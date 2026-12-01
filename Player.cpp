#include "Player.h"
#include "GameConfig.h"
#include <windows.h>
#include <algorithm>

using namespace DirectX;

Player::Player()
    : m_posX(-2.0f),
    m_posY(0.0f),
    m_speed(1.0f),
    m_startPosX(-2.0f),
    m_startPosY(0.0f),
    m_targetPosX(-2.0f),
    m_targetPosY(0.0f),
    m_interpolationElapsed(0.0f),
    m_interpolationDuration(0.0f)
{
}

Player::~Player()
{
}

// --------------------------------------------------------
// プレイヤーの移動
// --------------------------------------------------------
void Player::Update(float deltaTime, bool acceptInput)
{
    UpdateFromInput(deltaTime,GetInputMask(acceptInput));
}

// --------------------------------------------------------
// 座標を直接設定
// --------------------------------------------------------
void Player::SetPosition(float x, float y)
{
    m_posX = x;
    m_posY = y;

    // 補間情報も初期化
    m_startPosX = x;
    m_startPosY = y;

    m_targetPosX = x;
    m_targetPosY = y;

    m_interpolationElapsed = 0.0f;
    m_interpolationDuration = 0.0f;
}

// --------------------------------------------------------
// 補間先の座標を設定
// --------------------------------------------------------
void Player::SetTargetPosition(
    float x,
    float y,
    float duration
)
{
    // 現在位置を補間開始位置にする
    m_startPosX = m_posX;
    m_startPosY = m_posY;

    // 新しい目標座標
    m_targetPosX = x;
    m_targetPosY = y;

    // 補間時間を初期化
    m_interpolationElapsed = 0.0f;
    m_interpolationDuration = duration;

    // 補間時間が0以下なら即座に設定
    if (duration <= 0.0f)
    {
        SetPosition(x, y);
    }
}

// --------------------------------------------------------
// 補間処理
// --------------------------------------------------------
void Player::UpdateInterpolation(float deltaTime)
{
    if (m_interpolationDuration <= 0.0f)
    {
        return;
    }

    if (deltaTime <= 0.0f)
    {
        return;
    }

    // 経過時間を更新
    m_interpolationElapsed += deltaTime;

    // 補間の進行度
    float alpha =
        m_interpolationElapsed / m_interpolationDuration;

    // 0～1に制限
    if (alpha >= 1.0f)
    {
        alpha = 1.0f;
    }

    // X座標の補間
    m_posX = m_startPosX +
        (m_targetPosX - m_startPosX) * alpha;

    // Y座標の補間
    m_posY = m_startPosY +
        (m_targetPosY - m_startPosY) * alpha;

    // 補間完了
    if (alpha >= 1.0f)
    {
        m_posX = m_targetPosX;
        m_posY = m_targetPosY;

        m_interpolationDuration = 0.0f;
    }
}

// --------------------------------------------------------
// ワールド行列
// --------------------------------------------------------
XMMATRIX Player::GetWorldMatrix(float t)
{
    XMMATRIX mRotate =
        XMMatrixRotationRollPitchYaw(t, t, 0.0f);

    XMMATRIX mScale =
        XMMatrixScaling(0.55f, 0.55f, 0.55f);

    XMMATRIX mTranslate =
        XMMatrixTranslation(m_posX, m_posY, 0.0f);

    // 拡大縮小 → 回転 → 移動の順番で適用
    return mScale * mRotate * mTranslate;
}

unsigned int Player::GetInputMask(bool acceptInput) const
{
    if (!acceptInput)
    {
        return 0;
    }

    unsigned int inputMask = 0;

    if (GetAsyncKeyState(VK_LEFT) & 0x8000)
        inputMask |= PlayerInputLeft;

    if (GetAsyncKeyState(VK_RIGHT) & 0x8000)
        inputMask |= PlayerInputRight;

    if (GetAsyncKeyState(VK_UP) & 0x8000)
        inputMask |= PlayerInputUp;

    if (GetAsyncKeyState(VK_DOWN) & 0x8000)
        inputMask |= PlayerInputDown;

    return inputMask;
}

void Player::UpdateFromInput(float deltaTime,unsigned int inputMask)
{
    if (deltaTime <= 0.0f)
    {
        return;
    }

    float moveAmount = m_speed * deltaTime;

    if (inputMask & PlayerInputLeft)
        m_posX -= moveAmount;

    if (inputMask & PlayerInputRight)
        m_posX += moveAmount;

    if (inputMask & PlayerInputUp)
        m_posY += moveAmount;

    if (inputMask & PlayerInputDown)
        m_posY -= moveAmount;

    // プレイヤーがフィールドの外へ出ないように制限する
    m_posX = std::clamp(m_posX, GameConfig::ArenaMinX, GameConfig::ArenaMaxX);
    m_posY = std::clamp(m_posY, GameConfig::ArenaMinY, GameConfig::ArenaMaxY);
}