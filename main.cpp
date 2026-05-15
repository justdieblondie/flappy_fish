#include <box2d/box2d.h>
#include <raylib.h>

#include <algorithm>
#include <cmath>
#include <deque>
#include <string>
#include <vector>

struct ObstacleBlock
{
    b2BodyId body = b2_nullBodyId;
    float localX = 0.0f;
    float localY = 0.0f;
    float width = 0.0f;
    float height = 0.0f;
    Color color = WHITE;
    bool released = false;
    float syncedSpeed = -1.0f;
};

struct Obstacle
{
    float x;
    float gapY;
    bool scored;
    bool touchingFish;
    bool lifeTaken;
    std::vector<ObstacleBlock> blocks;
};

struct HeartPickup
{
    float x;
    float y;
    bool collected;
};

constexpr float ToMeters(float pixels)
{
    return pixels / 40.0f;
}

constexpr float ToPixels(float meters)
{
    return meters * 40.0f;
}

int main()
{
    const int screenWidth = 1200;
    const int screenHeight = 600;
    const float seaFloorY = 548.0f;

    InitWindow(screenWidth, screenHeight, "Flappy Fish 2.0");
    SetTargetFPS(90);

    Texture2D fishTexture = LoadTexture("assets/fish.png");
    if (fishTexture.id > 0)
    {
        SetTextureFilter(fishTexture, TEXTURE_FILTER_BILINEAR);
    }

    enum class GameState
    {
        Start,
        Playing,
        GameOver
    };

    GameState state = GameState::Start;
    std::deque<Obstacle> obstacles;
    std::vector<HeartPickup> heartPickups;

    const float fishX = 160.0f;
    float fishY = screenHeight * 0.5f;
    float fishVelocity = 0.0f;
    float restingFishRotation = 0.0f;
    bool fishRestingOnSeaFloor = false;

    const float gravity = 930.0f;
    const float swimForce = -365.0f;
    const float fishDrawSize = 92.0f;
    const float fishCollisionWidth = 58.0f;
    const float fishCollisionHeight = 42.0f;

    const float obstacleWidth = 72.0f;
    const float obstacleGap = 178.0f;
    const float baseObstacleSpacing = 295.0f;
    const float baseObstacleSpeed = 225.0f;
    const float obstacleBlockSize = 8.0f;
    const float obstacleSpawnLead = 520.0f;
    const float pickupHeartPixelSize = 4.0f;
    const float gameOverMotionDuration = 1.0f;
    const float gameOverRestartDelay = 0.5f;
    const int defaultLives = 3;
    const int extraLivesCodeBonus = 10;
    const std::string extraLivesCode = "wikagra";

    const Color obstacleColor = {27, 115, 126, 255};
    const Color obstacleHighlightColor = {42, 151, 144, 255};
    const Color obstacleBoltColor = {255, 206, 83, 255};

    int score = 0;
    int record = 0;
    int lives = defaultLives;
    int obstaclesCreated = 0;
    int nextGameLivesOverride = 0;
    float gameOverMotionTimer = 0.0f;
    float gameOverRestartTimer = 0.0f;
    std::string extraLivesCodeProgress;

    b2WorldId worldId = b2_nullWorldId;

    auto createWorld = [&]()
    {
        if (B2_IS_NON_NULL(worldId))
        {
            b2DestroyWorld(worldId);
        }

        b2WorldDef worldDef = b2DefaultWorldDef();
        worldDef.gravity = {0.0f, ToMeters(gravity)};
        worldId = b2CreateWorld(&worldDef);

        b2BodyDef floorBodyDef = b2DefaultBodyDef();
        floorBodyDef.type = b2_staticBody;
        floorBodyDef.position = {ToMeters(screenWidth * 0.5f), ToMeters(seaFloorY + 4.0f)};
        b2BodyId floorBody = b2CreateBody(worldId, &floorBodyDef);

        b2ShapeDef floorShapeDef = b2DefaultShapeDef();
        floorShapeDef.material.friction = 0.55f;
        floorShapeDef.material.restitution = 0.08f;
        b2Polygon floorShape = b2MakeBox(ToMeters(screenWidth * 0.5f), ToMeters(4.0f));
        b2CreatePolygonShape(floorBody, &floorShapeDef, &floorShape);
    };

    auto difficultyLevel = [&]()
    {
        return score / 10;
    };

    auto currentObstacleSpeed = [&]()
    {
        return std::min(baseObstacleSpeed + difficultyLevel() * 34.0f, 430.0f);
    };

    auto currentObstacleSpacing = [&]()
    {
        return std::max(baseObstacleSpacing - difficultyLevel() * 18.0f, 205.0f);
    };

    auto updateExtraLivesCode = [&]()
    {
        int key = GetCharPressed();
        while (key > 0)
        {
            if (key >= 'A' && key <= 'Z')
            {
                key += 'a' - 'A';
            }

            if (key >= 'a' && key <= 'z')
            {
                extraLivesCodeProgress.push_back(static_cast<char>(key));
                if (extraLivesCodeProgress.size() > extraLivesCode.size())
                {
                    extraLivesCodeProgress.erase(0, extraLivesCodeProgress.size() - extraLivesCode.size());
                }

                if (extraLivesCodeProgress == extraLivesCode)
                {
                    lives += extraLivesCodeBonus;
                    nextGameLivesOverride = lives;
                    extraLivesCodeProgress.clear();
                }
            }
            else
            {
                extraLivesCodeProgress.clear();
            }

            key = GetCharPressed();
        }
    };

    auto freezePhysics = [&]()
    {
        fishVelocity = 0.0f;

        for (Obstacle &obstacle : obstacles)
        {
            for (ObstacleBlock &block : obstacle.blocks)
            {
                if (b2Body_IsValid(block.body))
                {
                    b2Body_SetLinearVelocity(block.body, {0.0f, 0.0f});
                    b2Body_SetAngularVelocity(block.body, 0.0f);
                    b2Body_SetAwake(block.body, false);
                }
            }
        }
    };

    auto drawPixelHeart = [](float x, float y, float pixelSize, Color color)
    {
        static constexpr char rows[6][8] = {
            "0110110",
            "1111111",
            "1111111",
            "0111110",
            "0011100",
            "0001000"};

        for (int row = 0; row < 6; ++row)
        {
            for (int column = 0; column < 7; ++column)
            {
                if (rows[row][column] == '1')
                {
                    DrawRectangle(
                        static_cast<int>(x + column * pixelSize),
                        static_cast<int>(y + row * pixelSize),
                        static_cast<int>(pixelSize),
                        static_cast<int>(pixelSize),
                        color);
                }
            }
        }
    };

    auto destroyObstacleBodies = [](Obstacle &obstacle)
    {
        for (ObstacleBlock &block : obstacle.blocks)
        {
            if (b2Body_IsValid(block.body))
            {
                b2DestroyBody(block.body);
                block.body = b2_nullBodyId;
            }
        }
    };

    auto createObstacleBlock = [&](Obstacle &obstacle, float localX, float localY, float width, float height, Color color)
    {
        b2BodyDef bodyDef = b2DefaultBodyDef();
        bodyDef.type = b2_kinematicBody;
        bodyDef.position = {ToMeters(obstacle.x + localX), ToMeters(localY)};

        b2BodyId body = b2CreateBody(worldId, &bodyDef);

        b2ShapeDef shapeDef = b2DefaultShapeDef();
        shapeDef.density = 0.65f;
        shapeDef.material.friction = 0.35f;
        shapeDef.material.restitution = 0.16f;

        b2Polygon shape = b2MakeBox(ToMeters(width * 0.5f), ToMeters(height * 0.5f));
        b2CreatePolygonShape(body, &shapeDef, &shape);

        obstacle.blocks.push_back({body, localX, localY, width, height, color, false});
    };

    auto createObstacleRectBlocks = [&](Obstacle &obstacle, float topY, float height)
    {
        const float bottomY = topY + height;

        for (float y = topY; y < bottomY; y += obstacleBlockSize)
        {
            const float blockHeight = std::min(obstacleBlockSize, bottomY - y);
            const float centerY = y + blockHeight * 0.5f;

            for (float x = 0.0f; x < obstacleWidth; x += obstacleBlockSize)
            {
                const float blockWidth = std::min(obstacleBlockSize, obstacleWidth - x);
                const float centerX = x + blockWidth * 0.5f;
                const bool highlighted = centerX >= 9.0f && centerX <= 25.0f;
                createObstacleBlock(
                    obstacle,
                    centerX,
                    centerY,
                    blockWidth,
                    blockHeight,
                    highlighted ? obstacleHighlightColor : obstacleColor);
            }
        }
    };

    auto createObstacleBoltBlocks = [&](Obstacle &obstacle, float centerY)
    {
        const float radius = 10.0f;
        const float centerX = obstacleWidth * 0.5f;
        const float step = obstacleBlockSize * 0.5f;

        for (float y = centerY - radius; y <= centerY + radius; y += step)
        {
            for (float x = centerX - radius; x <= centerX + radius; x += step)
            {
                const float dx = x - centerX;
                const float dy = y - centerY;

                if (dx * dx + dy * dy <= radius * radius)
                {
                    createObstacleBlock(obstacle, x, y, step, step, obstacleBoltColor);
                }
            }
        }
    };

    auto countObstacleRectBlocks = [&](float height)
    {
        if (height <= 0.0f)
        {
            return 0;
        }

        const int columns = static_cast<int>(std::ceil(obstacleWidth / obstacleBlockSize));
        const int rows = static_cast<int>(std::ceil(height / obstacleBlockSize));
        return columns * rows;
    };

    auto countObstacleBoltBlocks = [&]()
    {
        const float radius = 10.0f;
        const float centerX = obstacleWidth * 0.5f;
        const float centerY = 0.0f;
        const float step = obstacleBlockSize * 0.5f;
        int blockCount = 0;

        for (float y = centerY - radius; y <= centerY + radius; y += step)
        {
            for (float x = centerX - radius; x <= centerX + radius; x += step)
            {
                const float dx = x - centerX;
                const float dy = y - centerY;

                if (dx * dx + dy * dy <= radius * radius)
                {
                    blockCount += 1;
                }
            }
        }

        return blockCount;
    };

    const int obstacleBoltBlockCount = countObstacleBoltBlocks();

    auto estimateObstacleBlockCount = [&](const Obstacle &obstacle)
    {
        const float gapTop = obstacle.gapY - obstacleGap * 0.5f;
        const float gapBottom = obstacle.gapY + obstacleGap * 0.5f;
        return countObstacleRectBlocks(gapTop) +
               countObstacleRectBlocks(seaFloorY - gapBottom) +
               obstacleBoltBlockCount * 2;
    };

    auto rebuildObstacleBlocks = [&](Obstacle &obstacle)
    {
        destroyObstacleBodies(obstacle);
        obstacle.blocks.clear();
        obstacle.blocks.reserve(estimateObstacleBlockCount(obstacle));

        const float gapTop = obstacle.gapY - obstacleGap * 0.5f;
        const float gapBottom = obstacle.gapY + obstacleGap * 0.5f;

        createObstacleRectBlocks(obstacle, 0.0f, gapTop);
        createObstacleRectBlocks(obstacle, gapBottom, seaFloorY - gapBottom);
        createObstacleBoltBlocks(obstacle, gapTop);
        createObstacleBoltBlocks(obstacle, gapBottom);
    };

    auto syncObstacleBlocks = [&](Obstacle &obstacle, float speed)
    {
        const float speedMeters = ToMeters(speed);

        for (ObstacleBlock &block : obstacle.blocks)
        {
            if (!block.released && b2Body_IsValid(block.body))
            {
                b2Body_SetTransform(
                    block.body,
                    {ToMeters(obstacle.x + block.localX), ToMeters(block.localY)},
                    b2MakeRot(0.0f));
                if (block.syncedSpeed != speed)
                {
                    b2Body_SetLinearVelocity(block.body, {-speedMeters, 0.0f});
                    block.syncedSpeed = speed;
                }
            }
        }
    };

    auto currentImpactSpeed = [&](float obstacleSpeed)
    {
        return std::sqrt(obstacleSpeed * obstacleSpeed + fishVelocity * fishVelocity);
    };

    auto currentImpactStrength = [&](float impactSpeed)
    {
        const float fishSpeed = std::abs(fishVelocity);
        const float fishSpeedFactor = std::clamp(fishSpeed / 420.0f, 0.0f, 2.4f);
        const float impactFactor = std::clamp((impactSpeed - baseObstacleSpeed) / 360.0f, 0.0f, 2.4f);
        return 1.0f + fishSpeedFactor * 0.55f + impactFactor * 0.75f;
    };

    auto gapTopY = [&](const Obstacle &obstacle)
    {
        return obstacle.gapY - obstacleGap * 0.5f;
    };

    auto gapBottomY = [&](const Obstacle &obstacle)
    {
        return obstacle.gapY + obstacleGap * 0.5f;
    };

    auto isTopObstacleBlock = [](const Obstacle &obstacle, const ObstacleBlock &block)
    {
        return block.localY < obstacle.gapY;
    };

    auto freeEdgeY = [&](const Obstacle &obstacle, const ObstacleBlock &block)
    {
        return isTopObstacleBlock(obstacle, block) ? gapTopY(obstacle) : gapBottomY(obstacle);
    };

    auto anchoredSectionHeight = [&](const Obstacle &obstacle, const ObstacleBlock &block)
    {
        return isTopObstacleBlock(obstacle, block) ? gapTopY(obstacle) : seaFloorY - gapBottomY(obstacle);
    };

    auto freeEdgeWeakness = [&](const Obstacle &obstacle, const ObstacleBlock &block)
    {
        const float sectionHeight = std::max(anchoredSectionHeight(obstacle, block), obstacleBlockSize);
        const float distanceFromFreeEdge = std::abs(block.localY - freeEdgeY(obstacle, block));
        return 1.0f - std::clamp(distanceFromFreeEdge / sectionHeight, 0.0f, 1.0f);
    };

    auto releaseObstacleBlock = [&](const Obstacle &obstacle, ObstacleBlock &block, float hitX, float hitY, float impactSpeed, float obstacleSpeed)
    {
        if (block.released || !b2Body_IsValid(block.body))
        {
            return;
        }

        const b2Vec2 position = b2Body_GetPosition(block.body);
        const float blockX = ToPixels(position.x);
        const float blockY = ToPixels(position.y);
        float dx = blockX - hitX;
        float dy = blockY - hitY;
        float length = std::sqrt(dx * dx + dy * dy);

        if (length < 0.001f)
        {
            length = 1.0f;
            dx = 1.0f;
        }

        dx /= length;
        dy /= length;

        block.released = true;
        b2Body_SetType(block.body, b2_dynamicBody);
        b2Body_SetAwake(block.body, true);

        const float fishSpeed = std::abs(fishVelocity);
        const float kick = std::clamp(impactSpeed / 92.0f + fishSpeed / 260.0f, 2.2f, 12.5f);
        const int angularLimit = static_cast<int>(std::clamp(850.0f + currentImpactStrength(impactSpeed) * 520.0f, 900.0f, 2800.0f));
        const float edgeWeakness = freeEdgeWeakness(obstacle, block);
        const float openEdgeDirection = isTopObstacleBlock(obstacle, block) ? 1.0f : -1.0f;
        const float openEdgeKick = openEdgeDirection * currentImpactStrength(impactSpeed) * (1.25f + edgeWeakness * 2.25f);
        b2Body_SetLinearVelocity(
            block.body,
            {-ToMeters(obstacleSpeed) + dx * kick * (0.85f + edgeWeakness * 0.25f),
             ToMeters(fishVelocity) * 0.35f + dy * kick * 0.45f + openEdgeKick});
        b2Body_SetAngularVelocity(block.body, static_cast<float>(GetRandomValue(-angularLimit, angularLimit)) / 100.0f);
    };

    auto blocksTouch = [](const ObstacleBlock &a, const ObstacleBlock &b)
    {
        const float overlapSlack = 1.0f;
        const bool closeX = std::abs(a.localX - b.localX) <= (a.width + b.width) * 0.5f + overlapSlack;
        const bool closeY = std::abs(a.localY - b.localY) <= (a.height + b.height) * 0.5f + overlapSlack;
        return closeX && closeY;
    };

    auto releaseDisconnectedObstacleBlocks = [&](Obstacle &obstacle, float hitX, float hitY, float impactSpeed, float obstacleSpeed)
    {
        const int blockCount = static_cast<int>(obstacle.blocks.size());
        std::vector<char> connected(blockCount, false);
        std::vector<char> active(blockCount, false);
        std::vector<int> stack;
        stack.reserve(blockCount);

        const float cellSize = obstacleBlockSize;
        const int cellColumns = static_cast<int>(std::ceil(obstacleWidth / cellSize)) + 3;
        const int cellRows = static_cast<int>(std::ceil(seaFloorY / cellSize)) + 3;
        std::vector<int> cellHeads(cellColumns * cellRows, -1);
        std::vector<int> nextInCell(blockCount, -1);

        auto cellCoordinate = [&](float value, int limit)
        {
            return std::clamp(static_cast<int>(value / cellSize), 0, limit - 1);
        };

        auto cellIndex = [&](int cellX, int cellY)
        {
            return cellY * cellColumns + cellX;
        };

        for (int i = 0; i < blockCount; ++i)
        {
            const ObstacleBlock &block = obstacle.blocks[i];
            if (block.released || !b2Body_IsValid(block.body))
            {
                continue;
            }

            active[i] = true;
            const int cellX = cellCoordinate(block.localX, cellColumns);
            const int cellY = cellCoordinate(block.localY, cellRows);
            const int index = cellIndex(cellX, cellY);
            nextInCell[i] = cellHeads[index];
            cellHeads[index] = i;
        }

        auto markConnectedToAnchor = [&](bool topSection)
        {
            stack.clear();

            for (int i = 0; i < blockCount; ++i)
            {
                const ObstacleBlock &block = obstacle.blocks[i];
                if (!active[i])
                {
                    continue;
                }

                const bool isTopBlock = block.localY < obstacle.gapY;
                if (isTopBlock != topSection)
                {
                    continue;
                }

                const bool touchesAnchor = topSection
                                               ? block.localY - block.height * 0.5f <= 0.5f
                                               : block.localY + block.height * 0.5f >= seaFloorY - 0.5f;

                if (touchesAnchor)
                {
                    connected[i] = true;
                    stack.push_back(i);
                }
            }

            while (!stack.empty())
            {
                const int current = stack.back();
                stack.pop_back();
                const ObstacleBlock &currentBlock = obstacle.blocks[current];
                const int currentCellX = cellCoordinate(currentBlock.localX, cellColumns);
                const int currentCellY = cellCoordinate(currentBlock.localY, cellRows);

                for (int cellY = std::max(0, currentCellY - 2); cellY <= std::min(cellRows - 1, currentCellY + 2); ++cellY)
                {
                    for (int cellX = std::max(0, currentCellX - 2); cellX <= std::min(cellColumns - 1, currentCellX + 2); ++cellX)
                    {
                        for (int i = cellHeads[cellIndex(cellX, cellY)]; i != -1; i = nextInCell[i])
                        {
                            if (connected[i])
                            {
                                continue;
                            }

                            const ObstacleBlock &candidate = obstacle.blocks[i];
                            const bool isTopBlock = candidate.localY < obstacle.gapY;
                            if (isTopBlock != topSection)
                            {
                                continue;
                            }

                            if (blocksTouch(currentBlock, candidate))
                            {
                                connected[i] = true;
                                stack.push_back(i);
                            }
                        }
                    }
                }
            }
        };

        markConnectedToAnchor(true);
        markConnectedToAnchor(false);

        for (int i = 0; i < blockCount; ++i)
        {
            ObstacleBlock &block = obstacle.blocks[i];
            if (!block.released && b2Body_IsValid(block.body) && !connected[i])
            {
                releaseObstacleBlock(obstacle, block, hitX, hitY, impactSpeed * 0.72f, obstacleSpeed);
            }
        }
    };

    auto damageObstacle = [&](Obstacle &obstacle, const Rectangle &fishCollider, float obstacleSpeed)
    {
        const float centerX = fishCollider.x + fishCollider.width * 0.5f;
        const float centerY = fishCollider.y + fishCollider.height * 0.5f;
        const float impactSpeed = currentImpactSpeed(obstacleSpeed);
        const float impactStrength = currentImpactStrength(impactSpeed);
        const float damageRadius = std::clamp(
            obstacleBlockSize * (1.8f + impactStrength * 2.35f),
            obstacleBlockSize * 2.0f,
            obstacleBlockSize * 12.0f);
        const float fractureRadius = std::clamp(
            damageRadius + obstacleBlockSize * impactStrength * 1.4f,
            damageRadius,
            obstacleBlockSize * 16.0f);
        bool releasedAnyBlock = false;

        for (ObstacleBlock &block : obstacle.blocks)
        {
            if (block.released || !b2Body_IsValid(block.body))
            {
                continue;
            }

            const float blockX = obstacle.x + block.localX;
            const float blockY = block.localY;
            const float closestX = std::clamp(blockX, fishCollider.x, fishCollider.x + fishCollider.width);
            const float closestY = std::clamp(blockY, fishCollider.y, fishCollider.y + fishCollider.height);
            const float dx = blockX - closestX;
            const float dy = blockY - closestY;
            const float distanceSquared = dx * dx + dy * dy;
            const float edgeWeakness = freeEdgeWeakness(obstacle, block);
            const float sectionDamageRadius = damageRadius * (0.72f + edgeWeakness * 0.56f + std::clamp((impactStrength - 1.0f) * 0.08f, 0.0f, 0.18f));
            const float sectionFractureRadius = fractureRadius * (0.74f + edgeWeakness * 0.42f);
            const float sectionDamageRadiusSquared = sectionDamageRadius * sectionDamageRadius;
            const float sectionFractureRadiusSquared = sectionFractureRadius * sectionFractureRadius;
            const float distanceFromFreeEdge = std::abs(block.localY - freeEdgeY(obstacle, block));
            const float chippedLipDepth = obstacleBlockSize * (2.0f + impactStrength * 2.1f);
            const bool fragileLipBlock = distanceFromFreeEdge <= chippedLipDepth;

            if (distanceSquared <= sectionDamageRadiusSquared ||
                (fragileLipBlock && distanceSquared <= sectionFractureRadiusSquared * 0.82f))
            {
                const float distance = std::sqrt(distanceSquared);
                const float centeredHitBoost = 1.0f + (1.0f - std::clamp(distance / sectionDamageRadius, 0.0f, 1.0f)) * 0.35f;
                const float lipBoost = fragileLipBlock ? 1.0f + edgeWeakness * 0.28f : 1.0f;
                releaseObstacleBlock(obstacle, block, centerX, centerY, impactSpeed * centeredHitBoost * lipBoost, obstacleSpeed);
                releasedAnyBlock = true;
            }
            else if (impactStrength > 1.35f && distanceSquared <= sectionFractureRadiusSquared)
            {
                const float ringProgress = std::sqrt(distanceSquared) / sectionFractureRadius;
                const int fracturePattern = static_cast<int>(block.localX / obstacleBlockSize) +
                                            static_cast<int>(block.localY / obstacleBlockSize) * 3 +
                                            (isTopObstacleBlock(obstacle, block) ? 1 : 4);
                const float fractureChance = std::clamp((impactStrength - 1.35f) * (0.18f + edgeWeakness * 0.36f), 0.0f, 0.86f);

                if ((fracturePattern % 7) < static_cast<int>(fractureChance * 7.0f * (1.18f - ringProgress * 0.5f)))
                {
                    releaseObstacleBlock(obstacle, block, centerX, centerY, impactSpeed * (0.68f + edgeWeakness * 0.28f), obstacleSpeed);
                    releasedAnyBlock = true;
                }
            }
            else if (impactStrength > 2.25f && distanceSquared <= sectionFractureRadiusSquared * (1.05f + edgeWeakness * 0.35f))
            {
                const int fracturePattern = static_cast<int>(block.localX / obstacleBlockSize) * 5 +
                                            static_cast<int>(block.localY / obstacleBlockSize) +
                                            (isTopObstacleBlock(obstacle, block) ? 2 : 6);

                if (fracturePattern % 11 == 0)
                {
                    releaseObstacleBlock(obstacle, block, centerX, centerY, impactSpeed * (0.55f + edgeWeakness * 0.2f), obstacleSpeed);
                    releasedAnyBlock = true;
                }
            }
        }

        if (releasedAnyBlock)
        {
            releaseDisconnectedObstacleBlocks(obstacle, centerX, centerY, impactSpeed * impactStrength, obstacleSpeed);
        }
    };

    auto addObstacle = [&](float x, float gapY)
    {
        obstacles.push_back({x, gapY, false, false, false, {}});
        rebuildObstacleBlocks(obstacles.back());

        obstaclesCreated += 1;
        if (obstaclesCreated % 10 == 0)
        {
            heartPickups.push_back(
                {x + currentObstacleSpacing() * 0.5f,
                 static_cast<float>(GetRandomValue(120, static_cast<int>(seaFloorY - 120.0f))),
                 false});
        }
    };

    auto fillObstacleQueue = [&]()
    {
        while (obstacles.empty() || obstacles.back().x < screenWidth + obstacleSpawnLead)
        {
            const float obstacleX = obstacles.empty()
                                        ? screenWidth + obstacleSpawnLead
                                        : obstacles.back().x + currentObstacleSpacing();
            addObstacle(obstacleX, static_cast<float>(GetRandomValue(170, 415)));
        }
    };

    auto currentFishRotation = [&]()
    {
        return std::clamp(fishVelocity / 16.0f, -22.0f, 32.0f);
    };

    auto startGameOver = [&]()
    {
        state = GameState::GameOver;
        gameOverMotionTimer = gameOverMotionDuration;
        gameOverRestartTimer = gameOverRestartDelay;
    };

    auto clampFishToSeaFloor = [&]()
    {
        const float lowestFishY = seaFloorY - fishCollisionHeight * 0.5f;
        if (fishY > lowestFishY)
        {
            if (!fishRestingOnSeaFloor)
            {
                restingFishRotation = currentFishRotation();
                fishRestingOnSeaFloor = true;
            }

            fishY = lowestFishY;
            fishVelocity = 0.0f;
        }
    };

    auto advanceWorldObjects = [&](float stepDt, float speed)
    {
        for (Obstacle &obstacle : obstacles)
        {
            obstacle.x -= speed * stepDt;
            syncObstacleBlocks(obstacle, speed);
        }

        for (HeartPickup &heart : heartPickups)
        {
            if (!heart.collected)
            {
                heart.x -= speed * stepDt;
            }
        }
    };

    auto fishOverlapsObstacleX = [&](const Rectangle &fishCollider, const Obstacle &obstacle)
    {
        return fishCollider.x + fishCollider.width >= obstacle.x &&
               fishCollider.x <= obstacle.x + obstacleWidth;
    };

    auto fishTouchesObstacle = [&](const Rectangle &fishCollider, const Obstacle &obstacle)
    {
        if (!fishOverlapsObstacleX(fishCollider, obstacle))
        {
            return false;
        }

        for (const ObstacleBlock &block : obstacle.blocks)
        {
            if (block.released || !b2Body_IsValid(block.body))
            {
                continue;
            }

            Rectangle blockCollider = {
                obstacle.x + block.localX - block.width * 0.5f,
                block.localY - block.height * 0.5f,
                block.width,
                block.height};

            if (CheckCollisionRecs(fishCollider, blockCollider))
            {
                return true;
            }
        }

        return false;
    };

    auto obstacleCanBeRemoved = [&](const Obstacle &obstacle)
    {
        bool hasReleasedBlocks = false;
        bool hasVisibleReleasedBlocks = false;

        for (const ObstacleBlock &block : obstacle.blocks)
        {
            if (!block.released || !b2Body_IsValid(block.body))
            {
                continue;
            }

            hasReleasedBlocks = true;
            const b2Vec2 position = b2Body_GetPosition(block.body);
            const float blockX = ToPixels(position.x);
            const float blockY = ToPixels(position.y);

            if (blockX + block.width * 0.5f > -160.0f &&
                blockX - block.width * 0.5f < screenWidth + 160.0f &&
                blockY + block.height * 0.5f > -160.0f &&
                blockY - block.height * 0.5f < screenHeight + 160.0f)
            {
                hasVisibleReleasedBlocks = true;
                break;
            }
        }

        if (hasReleasedBlocks)
        {
            return !hasVisibleReleasedBlocks;
        }

        return obstacle.x + obstacleWidth < -40.0f;
    };

    auto removeExpiredObstacles = [&]()
    {
        while (!obstacles.empty() && obstacleCanBeRemoved(obstacles.front()))
        {
            destroyObstacleBodies(obstacles.front());
            obstacles.pop_front();
        }
    };

    auto resetGame = [&]()
    {
        createWorld();
        state = GameState::Playing;
        obstacles.clear();
        heartPickups.clear();
        score = 0;
        lives = nextGameLivesOverride > 0 ? nextGameLivesOverride : defaultLives;
        nextGameLivesOverride = 0;
        obstaclesCreated = 0;
        gameOverMotionTimer = 0.0f;
        gameOverRestartTimer = 0.0f;
        extraLivesCodeProgress.clear();
        restingFishRotation = 0.0f;
        fishRestingOnSeaFloor = false;
        fishY = screenHeight * 0.5f;
        fishVelocity = swimForce;
        fillObstacleQueue();
    };

    createWorld();

    while (!WindowShouldClose())
    {
        const float dt = GetFrameTime();
        const bool swimPressed = IsKeyPressed(KEY_SPACE) || IsMouseButtonPressed(MOUSE_BUTTON_LEFT);

        if (state == GameState::Start)
        {
            updateExtraLivesCode();

            if (swimPressed)
            {
                resetGame();
            }
        }
        else if (state == GameState::GameOver)
        {
            updateExtraLivesCode();

            if (gameOverRestartTimer > 0.0f)
            {
                gameOverRestartTimer = std::max(0.0f, gameOverRestartTimer - dt);
            }

            if (gameOverMotionTimer > 0.0f)
            {
                const float motionDt = std::min(dt, gameOverMotionTimer);
                const float obstacleSpeed = currentObstacleSpeed();
                fishVelocity += gravity * motionDt;
                fishY += fishVelocity * motionDt;
                clampFishToSeaFloor();
                advanceWorldObjects(motionDt, obstacleSpeed);

                Rectangle fishCollider = {
                    fishX - fishCollisionWidth * 0.5f,
                    fishY - fishCollisionHeight * 0.5f,
                    fishCollisionWidth,
                    fishCollisionHeight};

                for (Obstacle &obstacle : obstacles)
                {
                    if (fishTouchesObstacle(fishCollider, obstacle))
                    {
                        obstacle.touchingFish = true;
                        damageObstacle(obstacle, fishCollider, obstacleSpeed);
                    }
                    else
                    {
                        obstacle.touchingFish = false;
                    }
                }

                b2World_Step(worldId, motionDt, 4);
                gameOverMotionTimer -= motionDt;

                if (gameOverMotionTimer <= 0.0f)
                {
                    gameOverMotionTimer = 0.0f;
                    freezePhysics();
                }
            }

            if (swimPressed && gameOverRestartTimer <= 0.0f)
            {
                resetGame();
            }
        }
        else
        {
            if (swimPressed)
            {
                fishVelocity = swimForce;
            }

            fishVelocity += gravity * dt;
            fishY += fishVelocity * dt;

            Rectangle fishCollider = {
                fishX - fishCollisionWidth * 0.5f,
                fishY - fishCollisionHeight * 0.5f,
                fishCollisionWidth,
                fishCollisionHeight};

            if (fishCollider.y < 0.0f || fishCollider.y + fishCollider.height > seaFloorY)
            {
                startGameOver();
                clampFishToSeaFloor();
            }

            const float obstacleSpeed = currentObstacleSpeed();

            for (Obstacle &obstacle : obstacles)
            {
                obstacle.x -= obstacleSpeed * dt;
                syncObstacleBlocks(obstacle, obstacleSpeed);

                const bool touchedObstacle = fishTouchesObstacle(fishCollider, obstacle);
                if (touchedObstacle)
                {
                    if (!obstacle.lifeTaken)
                    {
                        obstacle.lifeTaken = true;
                        lives -= 1;
                        if (lives <= 0)
                        {
                            startGameOver();
                        }
                    }

                    obstacle.touchingFish = true;
                    damageObstacle(obstacle, fishCollider, obstacleSpeed);
                }
                else
                {
                    obstacle.touchingFish = false;
                }

                if (!obstacle.scored && obstacle.x + obstacleWidth < fishX)
                {
                    obstacle.scored = true;
                    score += 1;
                    record = std::max(record, score);
                }
            }

            for (HeartPickup &heart : heartPickups)
            {
                if (heart.collected)
                {
                    continue;
                }

                heart.x -= obstacleSpeed * dt;
                Rectangle heartCollider = {
                    heart.x,
                    heart.y,
                    pickupHeartPixelSize * 7.0f,
                    pickupHeartPixelSize * 6.0f};

                if (CheckCollisionRecs(fishCollider, heartCollider))
                {
                    heart.collected = true;
                    lives += 1;
                }
            }

            b2World_Step(worldId, dt, 4);

            removeExpiredObstacles();

            fillObstacleQueue();

            heartPickups.erase(
                std::remove_if(
                    heartPickups.begin(),
                    heartPickups.end(),
                    [](const HeartPickup &heart)
                    {
                        return heart.collected || heart.x < -60.0f;
                    }),
                heartPickups.end());
        }

        BeginDrawing();
        ClearBackground({77, 188, 219, 255});

        DrawCircle(120, 115, 42, {102, 211, 232, 80});
        DrawCircle(665, 170, 28, {124, 226, 238, 90});
        DrawCircle(500, 75, 18, {159, 236, 244, 85});

        for (const Obstacle &obstacle : obstacles)
        {
            for (const ObstacleBlock &block : obstacle.blocks)
            {
                if (!b2Body_IsValid(block.body))
                {
                    continue;
                }

                float blockX = obstacle.x + block.localX;
                float blockY = block.localY;
                float angle = 0.0f;

                if (block.released)
                {
                    const b2Vec2 position = b2Body_GetPosition(block.body);
                    const b2Rot rotation = b2Body_GetRotation(block.body);
                    blockX = ToPixels(position.x);
                    blockY = ToPixels(position.y);
                    angle = b2Rot_GetAngle(rotation) * RAD2DEG;
                }

                if (blockX + block.width * 0.5f < 0.0f ||
                    blockX - block.width * 0.5f > screenWidth ||
                    blockY + block.height * 0.5f < 0.0f ||
                    blockY - block.height * 0.5f > screenHeight)
                {
                    continue;
                }

                Rectangle rectangle = {
                    blockX,
                    blockY,
                    block.width,
                    block.height};
                Vector2 origin = {block.width * 0.5f, block.height * 0.5f};
                DrawRectanglePro(rectangle, origin, angle, block.color);
            }
        }

        for (const HeartPickup &heart : heartPickups)
        {
            if (!heart.collected)
            {
                drawPixelHeart(heart.x, heart.y, pickupHeartPixelSize, RED);
            }
        }

        DrawRectangle(0, static_cast<int>(seaFloorY), screenWidth, screenHeight - static_cast<int>(seaFloorY), {228, 187, 104, 255});
        DrawRectangle(0, static_cast<int>(seaFloorY), screenWidth, 8, {196, 152, 72, 255});

        const float fishRotation = fishRestingOnSeaFloor ? restingFishRotation : currentFishRotation();
        if (fishTexture.id > 0)
        {
            Rectangle source = {0.0f, 0.0f, static_cast<float>(fishTexture.width), static_cast<float>(fishTexture.height)};
            Rectangle destination = {fishX, fishY, fishDrawSize, fishDrawSize};
            Vector2 origin = {fishDrawSize * 0.5f, fishDrawSize * 0.5f};
            DrawTexturePro(fishTexture, source, destination, origin, fishRotation, WHITE);
        }
        else
        {
            DrawEllipse(static_cast<int>(fishX), static_cast<int>(fishY), 34.0f, 22.0f, GOLD);
            DrawTriangle(
                {fishX - 30.0f, fishY},
                {fishX - 58.0f, fishY - 20.0f},
                {fishX - 58.0f, fishY + 20.0f},
                ORANGE);
            DrawCircle(static_cast<int>(fishX + 18.0f), static_cast<int>(fishY - 6.0f), 5.0f, BLACK);
        }

        const char *scoreText = TextFormat("%d", score);
        if (state != GameState::GameOver)
        {
            DrawText(scoreText, screenWidth / 2 - MeasureText(scoreText, 56) / 2, 28, 56, WHITE);
        }

        const char *recordText = TextFormat("Record: %d", record);
        DrawText(recordText, screenWidth - MeasureText(recordText, 24) - 18, 18, 24, DARKBLUE);

        const int visibleLives = std::max(lives, 0);
        const char *livesText = TextFormat("%dx", visibleLives);
        const int livesFontSize = 28;
        const float heartPixelSize = 6.0f;
        const float heartX = 18.0f;
        const float heartY = 14.0f;

        drawPixelHeart(heartX, heartY, heartPixelSize, RED);
        DrawText(livesText, static_cast<int>(heartX + heartPixelSize * 7.0f + 14.0f), 17, livesFontSize, RED);

        if (state == GameState::Start)
        {
            const char *titleText = "Flappy Fish 2.0";
            const char *startText = "SPACE / CLICK";
            DrawText(titleText, screenWidth / 2 - MeasureText(titleText, 54) / 2, 215, 54, DARKBLUE);

            if (static_cast<int>(GetTime() * 2.0) % 2 == 0)
            {
                DrawText(startText, screenWidth / 2 - MeasureText(startText, 26) / 2, 292, 26, WHITE);
            }
        }
        else if (state == GameState::GameOver)
        {
            const char *overText = "Game Over";
            const char *restartText = "SPACE / CLICK to restart";
            const int finalScoreFontSize = 88;
            DrawRectangle(0, 0, screenWidth, screenHeight, {0, 55, 80, 80});
            DrawText(scoreText, screenWidth / 2 - MeasureText(scoreText, finalScoreFontSize) / 2, 145, finalScoreFontSize, WHITE);
            DrawText(overText, screenWidth / 2 - MeasureText(overText, 50) / 2, 238, 50, WHITE);
            DrawText(restartText, screenWidth / 2 - MeasureText(restartText, 24) / 2, 306, 24, RAYWHITE);
        }

        EndDrawing();
    }

    if (fishTexture.id > 0)
    {
        UnloadTexture(fishTexture);
    }

    if (B2_IS_NON_NULL(worldId))
    {
        b2DestroyWorld(worldId);
    }

    CloseWindow();

    return 0;
}
