#include "defines.h"

#if !FF_HAS_VISUAL
#include <memory>
#include <stddef.h>
#include <vector>
#include <string>
#include <filesystem>

#define FONTSTASH_IMPLEMENTATION
#include "../external/nanovg/fontstash.h"

#define STB_IMAGE_IMPLEMENTATION
#include "../external/nanovg/stb_image.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "../external/nanovg/stb_image_write.h"
#endif
