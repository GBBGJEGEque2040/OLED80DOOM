/*
 * raycaster.cpp
 *
 *  Created on: 28 gru 2026
 *      Author: grzeg
 */


#include "raycaster.hpp"

#include "input_uart.hpp"

#include <math.h>
#include <string.h>

namespace
{
const int kScreenWidth = 128;
const int kScreenHeight = 64;
const int kViewTop = 16;
const int kViewHeight = 48;
const int kMapSize = 16;
const int kMaxEnemies = 8;
const float kPi = 3.14159265358979323846f;
const float kTwoPi = 6.28318530717958647692f;
const float kFov = 1.0471975512f;

const uint8_t mapData[kMapSize][kMapSize] =
{
    {1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1},
    {1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1},
    {1,0,2,2,0,0,0,0,3,3,0,0,0,0,0,1},
    {1,0,2,0,0,4,0,0,3,0,0,5,5,0,0,1},
    {1,0,2,0,0,4,0,0,0,0,0,5,0,0,0,1},
    {1,0,0,0,0,4,0,0,0,6,0,0,0,0,0,1},
    {1,0,0,0,0,0,0,0,0,6,0,0,0,3,0,1},
    {1,0,0,0,0,0,0,0,0,0,0,0,0,3,0,1},
    {1,0,0,5,5,0,0,2,0,0,0,0,0,0,0,1},
    {1,0,0,5,0,0,0,2,0,4,4,0,0,0,0,1},
    {1,0,0,0,0,0,0,0,0,4,0,0,0,0,0,1},
    {1,0,3,0,0,6,6,0,0,0,0,0,5,5,0,1},
    {1,0,3,0,0,0,0,0,0,0,0,0,5,0,0,1},
    {1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1},
    {1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1},
    {1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1}
};

struct Enemy
{
    float x;
    float y;
    uint32_t attackAt;
    uint32_t attackStartedAt;
    uint32_t dyingAt;
    uint8_t state;
    uint8_t attacking;
};

const uint8_t kEnemyDead = 0U;
const uint8_t kEnemyAlive = 1U;
const uint8_t kEnemyDying = 2U;
const uint32_t kEnemyAttackWindupMs = 420U;
const uint32_t kEnemyAttackCooldownMs = 900U;
const uint32_t kEnemyDeathDurationMs = 720U;
const float kEnemyAttackRange = 1.15f;

float playerX;
float playerY;
float playerAngle;
int playerHealth;
int playerAmmo;
int kills;
int totalEnemies;
uint32_t gameClock;
uint32_t nextShotAt;
uint32_t playerNextDamageAt;
uint32_t playerDamageFlashUntil;
float recoil;
float muzzleFlash;
uint8_t previousRestart;
uint8_t gameState;
Enemy enemies[kMaxEnemies];
float zBuffer[kScreenWidth];

uint8_t mapAt(int x, int y)
{
    if ((x < 0) || (y < 0) || (x >= kMapSize) || (y >= kMapSize))
    {
        return 1U;
    }
    return mapData[y][x];
}

float wrapAngle(float angle)
{
    while (angle < 0.0f)
    {
        angle += kTwoPi;
    }
    while (angle >= kTwoPi)
    {
        angle -= kTwoPi;
    }
    return angle;
}

float angleDifference(float a, float b)
{
    float difference = wrapAngle(a - b);
    if (difference > kPi)
    {
        difference -= kTwoPi;
    }
    return difference;
}

bool isWall(float x, float y)
{
    return mapAt(static_cast<int>(x), static_cast<int>(y)) != 0U;
}

void setPixel(uint8_t *buffer, int x, int y, bool on)
{
    if ((x < 0) || (x >= kScreenWidth) || (y < 0) || (y >= kScreenHeight))
    {
        return;
    }
    const uint16_t index = static_cast<uint16_t>((y >> 3) * kScreenWidth + x);
    const uint8_t mask = static_cast<uint8_t>(1U << (y & 7));
    if (on)
    {
        buffer[index] |= mask;
    }
    else
    {
        buffer[index] &= static_cast<uint8_t>(~mask);
    }
}

void fillRect(uint8_t *buffer, int x, int y, int width, int height, bool on)
{
    for (int py = y; py < y + height; ++py)
    {
        for (int px = x; px < x + width; ++px)
        {
            setPixel(buffer, px, py, on);
        }
    }
}

int glyphIndex(char c)
{
    if ((c >= '0') && (c <= '9'))
    {
        return c - '0';
    }
    if ((c >= 'A') && (c <= 'Z'))
    {
        return 10 + c - 'A';
    }
    if (c == ':')
    {
        return 36;
    }
    return -1;
}

int appendUnsigned(char *buffer, int pos, uint32_t value)
{
    char digits[10];
    int digitCount = 0;
    do
    {
        digits[digitCount++] = static_cast<char>('0' + (value % 10U));
        value /= 10U;
    } while (value != 0U);

    while (digitCount > 0)
    {
        buffer[pos++] = digits[--digitCount];
    }
    return pos;
}

int appendText(char *buffer, int pos, const char *text)
{
    while (*text != '\0')
    {
        buffer[pos++] = *text++;
    }
    return pos;
}

const uint8_t font3x5[37][5] =
{
    {7,5,5,5,7}, {2,6,2,2,7}, {7,1,7,4,7}, {7,1,7,1,7}, {5,5,7,1,1},
    {7,4,7,1,7}, {7,4,7,5,7}, {7,1,1,1,1}, {7,5,7,5,7}, {7,5,7,1,7},
    {2,5,7,5,5}, {6,5,6,5,6}, {3,4,4,4,3}, {6,5,5,5,6}, {7,4,6,4,7},
    {7,4,6,4,4}, {3,4,5,5,3}, {5,5,7,5,5}, {7,2,2,2,7}, {1,1,1,5,2},
    {5,5,6,5,5}, {4,4,4,4,7}, {5,7,7,5,5}, {5,7,7,7,5}, {2,5,5,5,2},
    {6,5,6,4,4}, {2,5,5,7,3}, {6,5,6,5,5}, {3,4,2,1,6}, {7,2,2,2,2},
    {5,5,5,5,7}, {5,5,5,5,2}, {5,5,7,7,5}, {5,5,2,5,5}, {5,5,2,2,2},
    {7,1,2,4,7}, {0,0,2,0,2}
};

void drawText(uint8_t *buffer, int x, int y, const char *text, bool on = true)
{
    while (*text != '\0')
    {
        const int index = glyphIndex(*text);
        if (index >= 0)
        {
            for (int row = 0; row < 5; ++row)
            {
                for (int col = 0; col < 3; ++col)
                {
                    if ((font3x5[index][row] & (1U << (2 - col))) != 0U)
                    {
                        setPixel(buffer, x + col, y + row, on);
                    }
                }
            }
        }
        x += 4;
        ++text;
    }
}

void drawTextScaled(uint8_t *buffer, int x, int y, const char *text, int scale, bool on)
{
    while (*text != '\0')
    {
        const int index = glyphIndex(*text);
        if (index >= 0)
        {
            for (int row = 0; row < 5; ++row)
            {
                for (int col = 0; col < 3; ++col)
                {
                    if ((font3x5[index][row] & (1U << (2 - col))) != 0U)
                    {
                        fillRect(buffer, x + col * scale, y + row * scale,
                                 scale, scale, on);
                    }
                }
            }
        }
        x += 4 * scale;
        ++text;
    }
}

void drawTextScaledCompact(uint8_t *buffer, int x, int y, const char *text,
                           int scale, bool on)
{
    while (*text != '\0')
    {
        if (*text == ' ')
        {
            x += (3 * scale) / 2;
            ++text;
            continue;
        }

        const int index = glyphIndex(*text);
        if (index >= 0)
        {
            for (int row = 0; row < 5; ++row)
            {
                for (int col = 0; col < 3; ++col)
                {
                    if ((font3x5[index][row] & (1U << (2 - col))) != 0U)
                    {
                        fillRect(buffer, x + col * scale, y + row * scale,
                                 scale, scale, on);
                    }
                }
            }
        }
        x += (4 * scale) - 1;
        ++text;
    }
}

void drawEndScreen(uint8_t *buffer)
{
    memset(buffer, 0, 1024U);
    fillRect(buffer, 0, 0, kScreenWidth, 1, true);
    fillRect(buffer, 0, kScreenHeight - 1, kScreenWidth, 1, true);
    fillRect(buffer, 0, 0, 1, kScreenHeight, true);
    fillRect(buffer, kScreenWidth - 1, 0, 1, kScreenHeight, true);

    for (int x = 5; x < (kScreenWidth - 5); x += 8)
    {
        setPixel(buffer, x, 3, true);
        setPixel(buffer, x, kScreenHeight - 4, true);
    }

    fillRect(buffer, 58, 5, 12, 8, true);
    fillRect(buffer, 59, 12, 10, 2, true);
    fillRect(buffer, 60, 7, 3, 3, false);
    fillRect(buffer, 65, 7, 3, 3, false);
    fillRect(buffer, 62, 11, 4, 1, false);

    const bool victory = gameState == 2U;
    fillRect(buffer, 12, 20, 104, 16, true);
    if (victory)
    {
        drawTextScaled(buffer, 37, 23, "YOU WIN", 2, false);
        drawText(buffer, 32, 41, "ALL TARGETS DOWN");
    }
    else
    {
        drawTextScaled(buffer, 29, 23, "GAME OVER", 2, false);
        drawText(buffer, 48, 41, "YOU DIED");
    }

    char killsText[16];
    int killsTextPos = appendText(killsText, 0, "KILLS: ");
    killsTextPos = appendUnsigned(killsText, killsTextPos,
                                  static_cast<uint32_t>(kills));
    killsText[killsTextPos] = '\0';
    drawText(buffer, 46, 49, killsText);
    drawText(buffer, 28, 56, "PRESS R TO RESTART");
}

float castRay(float rayX, float rayY, float *wallU, uint8_t *side, uint8_t *material)
{
    int mapX = static_cast<int>(playerX);
    int mapY = static_cast<int>(playerY);
    const float deltaX = (rayX == 0.0f) ? 1.0e30f : fabsf(1.0f / rayX);
    const float deltaY = (rayY == 0.0f) ? 1.0e30f : fabsf(1.0f / rayY);
    int stepX;
    int stepY;
    float sideX;
    float sideY;

    if (rayX < 0.0f)
    {
        stepX = -1;
        sideX = (playerX - static_cast<float>(mapX)) * deltaX;
    }
    else
    {
        stepX = 1;
        sideX = (static_cast<float>(mapX + 1) - playerX) * deltaX;
    }
    if (rayY < 0.0f)
    {
        stepY = -1;
        sideY = (playerY - static_cast<float>(mapY)) * deltaY;
    }
    else
    {
        stepY = 1;
        sideY = (static_cast<float>(mapY + 1) - playerY) * deltaY;
    }

    uint8_t hitSide = 0U;
    uint8_t tile = 1U;
    for (int steps = 0; steps < 48; ++steps)
    {
        if (sideX < sideY)
        {
            sideX += deltaX;
            mapX += stepX;
            hitSide = 0U;
        }
        else
        {
            sideY += deltaY;
            mapY += stepY;
            hitSide = 1U;
        }
        tile = mapAt(mapX, mapY);
        if (tile != 0U)
        {
            break;
        }
    }

    float distance;
    float hitCoordinate;
    if (hitSide == 0U)
    {
        distance = (static_cast<float>(mapX) - playerX + (1 - stepX) * 0.5f) / rayX;
        hitCoordinate = playerY + distance * rayY;
    }
    else
    {
        distance = (static_cast<float>(mapY) - playerY + (1 - stepY) * 0.5f) / rayY;
        hitCoordinate = playerX + distance * rayX;
    }
    if (distance < 0.05f)
    {
        distance = 0.05f;
    }
    hitCoordinate -= floorf(hitCoordinate);
    if (wallU != 0)
    {
        *wallU = hitCoordinate;
    }
    if (side != 0)
    {
        *side = hitSide;
    }
    if (material != 0)
    {
        *material = tile;
    }
    return distance;
}

bool isWallPixel(uint8_t material, uint8_t side, float distance, int x, int y)
{
    static const uint8_t bayer4[4][4] =
    {
        {0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}
    };
    const int shade = static_cast<int>(distance * 2.4f) + (side != 0U ? 4 : 0);
    int threshold = 15 - shade;
    if (threshold < 2)
    {
        threshold = 2;
    }
    if (threshold > 15)
    {
        threshold = 15;
    }

    const uint8_t pattern = bayer4[y & 3][x & 3];
    bool lit = pattern < threshold;
    if ((material == 2U) && ((x + y) % 5 == 0))
    {
        lit = !lit;
    }
    else if ((material == 3U) && ((y & 3) == 1))
    {
        lit = !lit;
    }
    else if ((material == 4U) && ((x & 3) == 0))
    {
        lit = !lit;
    }
    else if ((material == 5U) && ((x + 2 * y) % 7 == 0))
    {
        lit = !lit;
    }
    else if ((material == 6U) && ((y & 3) == 0))
    {
        lit = !lit;
    }
    return lit;
}

bool canOccupy(float x, float y)
{
    const float radius = 0.20f;
    return !isWall(x - radius, y - radius) &&
           !isWall(x + radius, y - radius) &&
           !isWall(x - radius, y + radius) &&
           !isWall(x + radius, y + radius);
}

void restartGame(void)
{
    playerX = 1.5f;
    playerY = 1.5f;
    playerAngle = 0.0f;
    playerHealth = 100;
    playerAmmo = 24;
    kills = 0;
    gameClock = 0U;
    nextShotAt = 0U;
    playerNextDamageAt = 0U;
    playerDamageFlashUntil = 0U;
    recoil = 0.0f;
    muzzleFlash = 0.0f;
    gameState = 0U;
    totalEnemies = kMaxEnemies;
    const float positions[kMaxEnemies][2] =
    {
        {6.5f, 1.5f}, {11.5f, 2.5f}, {13.5f, 5.5f}, {5.5f, 7.5f},
        {10.5f, 8.5f}, {3.5f, 11.5f}, {8.5f, 13.5f}, {13.5f, 13.5f}
    };
    for (int i = 0; i < kMaxEnemies; ++i)
    {
        enemies[i].x = positions[i][0];
        enemies[i].y = positions[i][1];
        enemies[i].attackAt = 500U;
        enemies[i].attackStartedAt = 0U;
        enemies[i].dyingAt = 0U;
        enemies[i].state = kEnemyAlive;
        enemies[i].attacking = 0U;
    }
}

void fireWeapon(uint32_t now)
{
    if ((gameState != 0U) || (playerAmmo <= 0) || (now < nextShotAt))
    {
        return;
    }
    --playerAmmo;
    nextShotAt = now + 280U;
    recoil = 1.0f;
    muzzleFlash = 0.18f;

    float wallDistance = castRay(cosf(playerAngle), sinf(playerAngle), 0, 0, 0);
    int target = -1;
    float targetDistance = wallDistance;
    for (int i = 0; i < kMaxEnemies; ++i)
    {
        if (enemies[i].state != kEnemyAlive)
        {
            continue;
        }
        const float dx = enemies[i].x - playerX;
        const float dy = enemies[i].y - playerY;
        const float distance = sqrtf(dx * dx + dy * dy);
        const float bearing = atan2f(dy, dx);
        if ((distance < targetDistance) &&
            (fabsf(angleDifference(bearing, playerAngle)) < 0.11f))
        {
            targetDistance = distance;
            target = i;
        }
    }
    if (target >= 0)
    {
        enemies[target].state = kEnemyDying;
        enemies[target].dyingAt = now;
        enemies[target].attacking = 0U;
        ++kills;
    }
}

void drawEnemy(uint8_t *buffer, int enemyIndex)
{
    const Enemy &enemy = enemies[enemyIndex];
    if (enemy.state == kEnemyDead)
    {
        return;
    }
    const bool dying = enemy.state == kEnemyDying;
    const bool attacking = enemy.attacking != 0U;
    const uint32_t deathElapsed = dying ? gameClock - enemy.dyingAt : 0U;
    const float deathProgress = dying
                                    ? static_cast<float>(deathElapsed) /
                                          static_cast<float>(kEnemyDeathDurationMs)
                                    : 0.0f;
    const float dx = enemy.x - playerX;
    const float dy = enemy.y - playerY;
    const float distance = sqrtf(dx * dx + dy * dy);
    const float bearing = atan2f(dy, dx);
    const float relative = angleDifference(bearing, playerAngle);
    const float correctedDistance = distance * cosf(relative);
    if ((correctedDistance <= 0.10f) || (fabsf(relative) > (kFov * 0.65f)))
    {
        return;
    }

    const int centerX = static_cast<int>((0.5f + relative / kFov) * kScreenWidth);
    const float deathScale = 1.0f - 0.25f * deathProgress;
    const float attackScale = attacking ? 1.10f : 1.0f;
    const int spriteHeight = static_cast<int>(kViewHeight / correctedDistance *
                                              0.62f * deathScale * attackScale);
    if (spriteHeight <= 0)
    {
        return;
    }
    const int spriteWidth = spriteHeight / 2;
    if (spriteWidth <= 0)
    {
        return;
    }
    const int style = enemyIndex % 3;
    const int top = (kViewTop + kViewHeight / 2) - spriteHeight / 2 +
                    static_cast<int>(deathProgress * 4.0f);
    const int left = centerX - spriteWidth / 2;
    for (int x = left; x < left + spriteWidth; ++x)
    {
        if ((x < 0) || (x >= kScreenWidth) || (correctedDistance >= zBuffer[x]))
        {
            continue;
        }
        const float u = (2.0f * static_cast<float>(x - left) / static_cast<float>(spriteWidth)) - 1.0f;
        for (int y = top; y < top + spriteHeight; ++y)
        {
            if ((y < kViewTop) || (y >= kScreenHeight))
            {
                continue;
            }
            const float baseV = (2.0f * static_cast<float>(y - top) /
                                 static_cast<float>(spriteHeight)) - 1.0f;
            const float v = baseV + (dying ? u * deathProgress * 0.55f : 0.0f);
            const float absU = fabsf(u);
            const bool head = (v > -0.92f) && (v < -0.34f) &&
                              (absU < (style == 2 ? 0.38f : 0.32f));
            const bool horns = (style != 1) && (v < -0.72f) &&
                               (absU > 0.25f) && (absU < 0.48f);
            const float shoulderWidth = style == 1 ? 0.66f : 0.54f;
            const bool shoulders = (v >= -0.38f) && (v < 0.04f) &&
                                   (absU < shoulderWidth);
            const bool body = (v >= -0.30f) && (v < 0.58f) &&
                              (absU < (0.43f - 0.10f * v));
            const bool arms = (v >= -0.10f) && (v < 0.48f) &&
                              (absU > 0.34f) && (absU < (attacking ? 0.80f : 0.58f));
            const bool legs = (v >= 0.52f) && (absU < 0.43f) &&
                              ((absU > 0.13f) || ((x + y) % 3 != 0));
            if (head || horns || shoulders || body || arms || legs)
            {
                const uint32_t dissolveFrame = deathElapsed / 90U;
                if (dying &&
                    (((static_cast<uint32_t>(x * 13 + y * 7) + dissolveFrame * 5U) & 7U) <
                     dissolveFrame))
                {
                    continue;
                }
                const bool eyes = (spriteHeight >= 10) && head &&
                                  (v > -0.68f) && (v < -0.48f) &&
                                  (fabsf(absU - 0.13f) < 0.08f);
                const bool armorSeam = (style == 1) && body &&
                                       (v > 0.10f) && (v < 0.18f) &&
                                       (absU < 0.30f);
                const bool kneeSeam = legs && (v > 0.72f) && (v < 0.80f) &&
                                      (absU > 0.16f);
                if (eyes)
                {
                    setPixel(buffer, x, y, attacking);
                }
                else if (armorSeam || kneeSeam)
                {
                    setPixel(buffer, x, y, false);
                }
                else
                {
                    setPixel(buffer, x, y, ((x + y + style) & 3) != 0);
                }
            }
        }

    }

    if (dying && (centerX >= 0) && (centerX < kScreenWidth) &&
        (correctedDistance < zBuffer[centerX]))
    {
        static const int8_t sparkX[8] = {-1, 0, 1, -1, 1, -1, 0, 1};
        static const int8_t sparkY[8] = {-1, -1, -1, 0, 0, 1, 1, 1};
        const int radius = 2 + static_cast<int>(deathElapsed / 100U) * 2;
        const int centerY = top + spriteHeight / 2;
        for (int i = 0; i < 8; ++i)
        {
            const int sparkRadius = radius + (i & 1);
            setPixel(buffer, centerX + sparkX[i] * sparkRadius,
                     centerY + sparkY[i] * sparkRadius, true);
        }
    }
}

void drawWeapon(uint8_t *buffer)
{
    const int kick = static_cast<int>(recoil * 3.0f);
    const int baseY = 61 + kick;
    fillRect(buffer, 55, baseY - 5, 18, 8, true);
    fillRect(buffer, 60, baseY - 9, 8, 5, true);
    fillRect(buffer, 62, baseY - 12, 4, 4, true);
    fillRect(buffer, 58, baseY - 3, 12, 4, false);
    if (muzzleFlash > 0.0f)
    {
        fillRect(buffer, 62, baseY - 17, 3, 5, true);
        fillRect(buffer, 60, baseY - 15, 7, 2, true);
        setPixel(buffer, 63, baseY - 20, true);
        setPixel(buffer, 59, baseY - 16, true);
        setPixel(buffer, 67, baseY - 16, true);
        setPixel(buffer, 63, baseY - 11, true);
    }
}
}

void Raycaster_Init(void)
{
    restartGame();
    previousRestart = 0U;
}

void Raycaster_Update(float deltaSeconds, int8_t turn, uint8_t keys)
{
    gameClock += static_cast<uint32_t>(deltaSeconds * 1000.0f);
    const uint8_t restartPressed = (keys & INPUT_KEY_RESTART) != 0U ? 1U : 0U;
    if ((restartPressed != 0U) && (previousRestart == 0U))
    {
        restartGame();
    }
    previousRestart = restartPressed;

    for (int i = 0; i < kMaxEnemies; ++i)
    {
        Enemy &enemy = enemies[i];
        if ((enemy.state == kEnemyDying) &&
            ((gameClock - enemy.dyingAt) >= kEnemyDeathDurationMs))
        {
            enemy.state = kEnemyDead;
        }
    }

    playerAngle = wrapAngle(playerAngle + static_cast<float>(turn) * 0.006f);
    if (gameState == 0U)
    {
        const float forward = ((keys & INPUT_KEY_FORWARD) != 0U ? 1.0f : 0.0f) -
                              ((keys & INPUT_KEY_BACKWARD) != 0U ? 1.0f : 0.0f);
        const float strafe = ((keys & INPUT_KEY_STRAFE_RIGHT) != 0U ? 1.0f : 0.0f) -
                             ((keys & INPUT_KEY_STRAFE_LEFT) != 0U ? 1.0f : 0.0f);
        float moveX = cosf(playerAngle) * forward - sinf(playerAngle) * strafe;
        float moveY = sinf(playerAngle) * forward + cosf(playerAngle) * strafe;
        const float magnitude = sqrtf(moveX * moveX + moveY * moveY);
        if (magnitude > 1.0f)
        {
            moveX /= magnitude;
            moveY /= magnitude;
        }
        const float moveSpeed = 2.1f * deltaSeconds;
        const float nextX = playerX + moveX * moveSpeed;
        const float nextY = playerY + moveY * moveSpeed;
        if (canOccupy(nextX, playerY))
        {
            playerX = nextX;
        }
        if (canOccupy(playerX, nextY))
        {
            playerY = nextY;
        }

        if ((keys & INPUT_KEY_FIRE) != 0U)
        {
            fireWeapon(gameClock);
        }

        for (int i = 0; i < kMaxEnemies; ++i)
        {
            Enemy &enemy = enemies[i];
            if (enemy.state != kEnemyAlive)
            {
                continue;
            }
            const float dx = playerX - enemy.x;
            const float dy = playerY - enemy.y;
            const float distance = sqrtf(dx * dx + dy * dy);
            if (enemy.attacking != 0U)
            {
                if ((gameClock - enemy.attackStartedAt) < kEnemyAttackWindupMs)
                {
                    continue;
                }

                enemy.attacking = 0U;
                enemy.attackAt = gameClock + kEnemyAttackCooldownMs;
                if ((distance <= kEnemyAttackRange) &&
                    (gameClock >= playerNextDamageAt))
                {
                    playerHealth -= 12;
                    playerNextDamageAt = gameClock + 650U;
                    playerDamageFlashUntil = gameClock + 220U;
                    if (playerHealth <= 0)
                    {
                        playerHealth = 0;
                        gameState = 1U;
                        break;
                    }
                }
                continue;
            }

            if (distance <= kEnemyAttackRange)
            {
                if (gameClock >= enemy.attackAt)
                {
                    enemy.attacking = 1U;
                    enemy.attackStartedAt = gameClock;
                }
            }
            else if (distance < 12.0f)
            {
                const float speed = 0.60f * deltaSeconds;
                const float nextEnemyX = enemy.x + dx / distance * speed;
                const float nextEnemyY = enemy.y + dy / distance * speed;
                if (canOccupy(nextEnemyX, enemy.y))
                {
                    enemy.x = nextEnemyX;
                }
                if (canOccupy(enemy.x, nextEnemyY))
                {
                    enemy.y = nextEnemyY;
                }
            }
        }

        if (gameState == 0U && kills >= totalEnemies)
        {
            bool deathAnimationsFinished = true;
            for (int i = 0; i < kMaxEnemies; ++i)
            {
                if (enemies[i].state == kEnemyDying)
                {
                    deathAnimationsFinished = false;
                    break;
                }
            }
            if (deathAnimationsFinished)
            {
                gameState = 2U;
            }
        }
    }

    if (recoil > 0.0f)
    {
        recoil -= deltaSeconds * 5.0f;
        if (recoil < 0.0f)
        {
            recoil = 0.0f;
        }
    }
    if (muzzleFlash > 0.0f)
    {
        muzzleFlash -= deltaSeconds;
        if (muzzleFlash < 0.0f)
        {
            muzzleFlash = 0.0f;
        }
    }
}

void Raycaster_Render(uint8_t *framebuffer)
{
    if (framebuffer == 0)
    {
        return;
    }
    if (gameState != 0U)
    {
        drawEndScreen(framebuffer);
        return;
    }

    memset(framebuffer, 0, 1024U);
    memset(framebuffer, 0xFF, 256U);

    const float cameraXStep = 2.0f / static_cast<float>(kScreenWidth);
    for (int x = 0; x < kScreenWidth; ++x)
    {
        const float cameraX = (static_cast<float>(x) + 0.5f) * cameraXStep - 1.0f;
        const float rayAngle = playerAngle + atanf(cameraX * tanf(kFov * 0.5f));
        const float rayX = cosf(rayAngle);
        const float rayY = sinf(rayAngle);
        float wallU = 0.0f;
        uint8_t side = 0U;
        uint8_t material = 1U;
        const float distance = castRay(rayX, rayY, &wallU, &side, &material);
        zBuffer[x] = distance;
        int wallHeight = static_cast<int>(static_cast<float>(kViewHeight) / distance);
        if (wallHeight > kViewHeight * 3)
        {
            wallHeight = kViewHeight * 3;
        }
        const int top = kViewTop + kViewHeight / 2 - wallHeight / 2;
        const int bottom = top + wallHeight;
        for (int y = kViewTop; y < kScreenHeight; ++y)
        {
            bool lit = false;
            if ((y >= top) && (y < bottom))
            {
                const int texel = static_cast<int>(wallU * 8.0f);
                lit = isWallPixel(material, side, distance, x + texel, y);
                if ((wallU < 0.015f) || (wallU > 0.985f))
                {
                    lit = !lit;
                }
            }
            else if (y < (kViewTop + kViewHeight / 2))
            {
                lit = (((x + y) & 7) == 0);
            }
            else
            {
                lit = (((x * 3 + y) & 15) == 0);
            }
            if (lit)
            {
                setPixel(framebuffer, x, y, true);
            }
        }
    }

    for (int i = 0; i < kMaxEnemies; ++i)
    {
        drawEnemy(framebuffer, i);
    }

    char hud[24];
    int hudPos = appendText(hud, 0, "HP");
    hudPos = appendUnsigned(hud, hudPos, static_cast<uint32_t>(playerHealth));
    hudPos = appendText(hud, hudPos, " AMMO");
    hudPos = appendUnsigned(hud, hudPos, static_cast<uint32_t>(playerAmmo));
    hudPos = appendText(hud, hudPos, " KILL:");
    hudPos = appendUnsigned(hud, hudPos, static_cast<uint32_t>(kills));
    hud[hudPos] = '\0';
    drawTextScaledCompact(framebuffer, 1, 3, hud, 2, false);

    const int heading = static_cast<int>((wrapAngle(playerAngle + kPi * 0.5f) +
                                          kPi / 8.0f) / (kPi / 4.0f)) & 7;
    static const int8_t compassX[8] = {0, 1, 1, 1, 0, -1, -1, -1};
    static const int8_t compassY[8] = {-1, -1, 0, 1, 1, 1, 0, -1};
    const int cx = 122;
    const int cy = 20;
    setPixel(framebuffer, cx, cy, true);
    setPixel(framebuffer, cx + compassX[heading], cy + compassY[heading], true);
    setPixel(framebuffer, cx + 2 * compassX[heading], cy + 2 * compassY[heading], true);
    setPixel(framebuffer, cx - compassY[heading], cy + compassX[heading], true);
    setPixel(framebuffer, cx + compassY[heading], cy - compassX[heading], true);

    drawWeapon(framebuffer);

    if (gameClock < playerDamageFlashUntil)
    {
        fillRect(framebuffer, 0, kViewTop, kScreenWidth, 1, true);
        fillRect(framebuffer, 0, kScreenHeight - 1, kScreenWidth, 1, true);
        fillRect(framebuffer, 0, kViewTop, 1, kViewHeight, true);
        fillRect(framebuffer, kScreenWidth - 1, kViewTop, 1, kViewHeight, true);
    }
}
