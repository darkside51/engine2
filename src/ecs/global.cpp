#include "global.h"
#include "chunk.h"

namespace engine::ecs {
namespace memory {
    Chunk ChunkPool::getChunk(const Chunk::TypeInfo & info) noexcept {
        return {allocator.alloc(), info}; // create chunk and return
    }

    void ChunkPool::returnChunk(Chunk & chunk) noexcept {
        void * mem = chunk.memory();
        chunk.release();
        allocator.free(mem); // return memory to pool
    }
}

}