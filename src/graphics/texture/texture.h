#pragma once

#include "graphics/render/rhi/common/runtime.h"
#include "common/shared_ref.h"

namespace engine::graphics {

struct ImageHandler { // for symplify async loadings
    rhi::runtime::ImagePtr image = nullptr;
};

using ImageHandlerPtr = sh_ptr<ImageHandler>;

// struct Texture {
//     rhi::runtime::ImagePtr image = nullptr;
//     rhi::SamplerValue sampler = {};

//     const rhi::ImageInfo*  getInfo() const noexcept {
//         if (image) {
//             return &image->getInfo();
//         }
//         return nullptr;
//     }
// };

}