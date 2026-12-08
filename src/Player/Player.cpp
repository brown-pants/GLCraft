#include "Player.h"
#include "../Math/VoxelRay.h"
#include "../World/World.h"
#include <algorithm>
#include <cmath>

namespace {
constexpr float horizontalScale = 100.0f;
constexpr float verticalScale = 120.0f;
constexpr float gravityScale = verticalScale * 60.0f;

bool isWet(glm::vec3 sample)
{
    const glm::ivec3 cell(glm::floor(sample));
    return sample.y < static_cast<float>(cell.y) + 0.8f && World::RunningWorld->getBlock(cell) == Water;
}

std::optional<VoxelHit> aimedBlock(const Camera& camera)
{
    auto& world = *World::RunningWorld;
    const auto hit = traceVoxel(camera.position, camera.front, 10.0f, [&world](glm::ivec3 cell) {
        const int type = world.getBlock(cell);
        return type != Air && type != Water;
    });
    if (hit && world.getBlock(hit->cell) != -1) return hit;
    return std::nullopt;
}
}

Player& Player::GetInstance()
{
    static Player instance;
    return instance;
}

Player::Player() = default;

void Player::init(const PlayerInfo& initial)
{
    info = initial;
    previousPosition = info.position;
    setFront(info.front);
    present(1);
}

void Player::move(int directions, float seconds)
{
    const int forward = !!(directions & Front) - !!(directions & Back);
    const int left = !!(directions & Left) - !!(directions & Right);
    if (forward == 0 && left == 0) return;
    const glm::vec3 horizontal = glm::normalize(glm::vec3(info.front.x, 0.0f, info.front.z));
    const glm::vec3 front = info.physical ? horizontal : info.front;
    const glm::vec3 side = glm::cross(camera.up, horizontal);
    const glm::vec3 direction = glm::normalize(front * static_cast<float>(forward) + side * static_cast<float>(left));
    const glm::vec3 displacement = direction * (info.move_speed * horizontalScale * seconds);
    if (info.physical)
    {
        moveAxis(0, displacement.x);
        moveAxis(2, displacement.z);
    }
    else info.position += displacement;
}

bool Player::moveAxis(int axis, float distance)
{
    if (!distance) return true;
    const int steps = std::max(1, static_cast<int>(std::ceil(std::abs(distance) / 0.25f)));
    const float stride = distance / steps;
    for (int i = 0; i < steps; ++i)
    {
        glm::vec3 test = info.position;
        test[axis] += stride;
        if (!obstacleTest(test))
        {
            info.position = test;
            continue;
        }
        float low = 0, high = 1;
        for (int iteration = 0; iteration < 6; ++iteration)
        {
            const float middle = (low + high) * 0.5f;
            test[axis] = info.position[axis] + stride * middle;
            if (obstacleTest(test)) high = middle;
            else low = middle;
        }
        info.position[axis] += stride * low;
        return false;
    }
    return true;
}

void Player::simulate(int directions, bool jumpPressed, bool jumpHeld, float seconds)
{
    previousPosition = info.position;
    move(directions, seconds);
    if (!info.physical) return;

    if (isSwim() && (!info.landing || isWet(info.position + glm::vec3(0, info.height - 0.2f, 0))))
    {
        info.dropSpeed = jumpHeld ? -0.05f * verticalScale : 0.05f * verticalScale;
    }
    else
    {
        if (jumpPressed && (info.landing || info.multipleJump)) info.dropSpeed = info.jump * verticalScale;
        info.dropSpeed = std::min(65.0f, info.dropSpeed + info.gravity * gravityScale * seconds);
    }

    if (!moveAxis(1, -info.dropSpeed * seconds))
    {
        info.landing = info.dropSpeed >= 0;
        info.dropSpeed = 0;
    }
    else info.landing = false;
}

void Player::setFront(const glm::vec3& front)
{
    info.front = front;
    camera.front = front;
}

void Player::present(float alpha)
{
    camera.position = glm::mix(previousPosition, info.position, alpha) + glm::vec3(0, info.height - 0.2f, 0);
}

void Player::dig()
{
    if (const auto hit = aimedBlock(camera)) World::RunningWorld->dig(hit->cell);
}

void Player::put(Block_Type blockType)
{
    const auto hit = aimedBlock(camera);
    if (hit && hit->previous) World::RunningWorld->put(*hit->previous, blockType);
}

bool Player::obstacleTest(const glm::vec3& position) const
{
    constexpr float epsilon = 0.00001f;
    const float width = info.width - epsilon;
    const float height = info.height - epsilon;
    auto& world = *World::RunningWorld;
    return world.physicalTest(position + glm::vec3(width, 0, width), height) ||
           world.physicalTest(position + glm::vec3(width, 0, -width), height) ||
           world.physicalTest(position + glm::vec3(-width, 0, width), height) ||
           world.physicalTest(position + glm::vec3(-width, 0, -width), height);
}

bool Player::isDive() const { return isWet(camera.position); }
bool Player::isSwim() const { return isWet(info.position + glm::vec3(0, info.height * 0.5f, 0)); }
