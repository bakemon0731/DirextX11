#pragma once

#include <d3d11.h>
#include <directxmath.h>

enum PlayerInputFlags : unsigned int
{
    PlayerInputLeft = 1u << 0,
    PlayerInputRight = 1u << 1,
    PlayerInputUp = 1u << 2,
    PlayerInputDown = 1u << 3
};

class Player
{
public:
    Player();
    ~Player();

    // プレイヤーの移動
    void Update(float deltaTime, bool acceptInput = true);

    // 座標を直接設定
    void SetPosition(float x, float y);

    // 補間先の座標を設定
    void SetTargetPosition(
        float x,
        float y,
        float duration
    );

    // 補間を更新
    void UpdateInterpolation(float deltaTime);

    // ワールド行列を取得
    DirectX::XMMATRIX GetWorldMatrix(float t);

    float GetPosX() const { return m_posX; }
    float GetPosY() const { return m_posY; }

    // キーボード入力を取得
    unsigned int GetInputMask(bool acceptInput) const;

    // 受け取った入力情報で移動
    void UpdateFromInput(float deltaTime,unsigned int inputMask);

private:
    // 現在の座標
    float m_posX;
    float m_posY;

    float m_speed;

    // 補間開始位置
    float m_startPosX;
    float m_startPosY;

    // 補間目標位置
    float m_targetPosX;
    float m_targetPosY;

    // 補間時間
    float m_interpolationElapsed;
    float m_interpolationDuration;
};