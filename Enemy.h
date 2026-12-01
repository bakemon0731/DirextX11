
#pragma once

#include <d3d11.h>
#include <directxmath.h>
#include <random>

class Enemy
{
public:
    Enemy();
    ~Enemy();

    // 2人のプレイヤーの位置を受け取って敵AIを更新
    void Update(
        float deltaTime,
        float playerAX,
        float playerAY,
        float playerBX,
        float playerBY
    );

    DirectX::XMMATRIX GetWorldMatrix(float t);

    float GetPosX() const { return m_posX; }
    float GetPosY() const { return m_posY; }

    bool IsAlive() const { return m_isAlive; }
    void Destroy() { m_isAlive = false; }

    void SetPosition(float x, float y)
    {
        m_posX = x;
        m_posY = y;
    }

    void SetAlive(bool alive)
    {
        m_isAlive = alive;
    }

private:
    // プレイヤーから逃げる力を計算
    void AddFleeForce(
        float playerX,
        float playerY,
        float& forceX,
        float& forceY
    ) const;

    // 自由移動する方向を決める
    void ChooseNewWanderDirection();

private:
    float m_posX;
    float m_posY;

    float m_speed;

    // 敵の現在の移動速度
    float m_velocityX;
    float m_velocityY;

    // 自由移動する方向
    float m_wanderDirectionX;
    float m_wanderDirectionY;

    // 自由移動方向を変更するまでの経過時間
    float m_wanderTimer;

    // 方向をランダムに決めるための乱数生成器
    std::mt19937 m_randomEngine;

    bool m_isAlive;


};
