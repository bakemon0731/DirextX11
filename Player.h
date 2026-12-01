#pragma once

#include <d3d11.h>
#include <directxmath.h>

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

    float GetPosX() { return m_posX; }
    float GetPosY() { return m_posY; }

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