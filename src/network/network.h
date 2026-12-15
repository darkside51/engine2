#pragma once

#include "network_service_curl.h"

namespace engine::network {

#if defined ENGINE_PLATFORM_LINUX || defined ENGINE_PLATFORM_WINDOWS
    using HttpNetworkService = CurlNetworkService;
#else
    static_assert(false);
#endif

}