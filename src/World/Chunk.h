#ifndef __CHUNK_H__
#define __CHUNK_H__

#include "Block.h"
#include <glm/glm.hpp>
#include <array>
#include <cstddef>
#include <cstdint>
#include <unordered_map>
#include <vector>

inline constexpr int CHUNK_X = 16;
inline constexpr int CHUNK_Z = 16;
inline constexpr int CHUNK_Y = 256;
inline constexpr int SEA_HORIZON = 120;

struct ChunkCoord
{
    int x = 0;
    int z = 0;
    bool operator==(const ChunkCoord& other) const { return x == other.x && z == other.z; }
    bool operator!=(const ChunkCoord& other) const { return !(*this == other); }

    struct Hash
    {
        std::size_t operator()(ChunkCoord coord) const noexcept;
    };

    static ChunkCoord fromBlock(int x, int z);
    glm::ivec3 origin() const { return {x * CHUNK_X, 0, z * CHUNK_Z}; }
};

struct ChunkMesh
{
    std::vector<float> textures;
    std::vector<glm::mat4> blocks;
    std::vector<glm::mat4> water;
    int minY = CHUNK_Y;
    int maxY = 0;
};

class Chunk
{
public:
    using Edits = std::unordered_map<int, Block_Type>;
    enum Side { Left, Right, Back, Front };
    using Border = std::array<Block, CHUNK_Y * CHUNK_X>;
    using Borders = std::array<Border, 4>;

    explicit Chunk(ChunkCoord coord);
    void generate(const Edits& edits);
    int get(int x, int y, int z) const;
    void set(int x, int y, int z, Block_Type type);
    Border border(Side side) const;
    ChunkMesh buildMesh(const Borders& neighbors) const;
    static int index(int x, int y, int z) { return (y * CHUNK_X + x) * CHUNK_Z + z; }

private:
    void generateTree(int y, int x, int z, int height);
    void generateCactus(int y, int x, int z, int height);
    void loadBlock(int x, int y, int z, Block_Type type);

    ChunkCoord coord;
    std::array<Block, CHUNK_X * CHUNK_Y * CHUNK_Z> blocks;
};

#endif
