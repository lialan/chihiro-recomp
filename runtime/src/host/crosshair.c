/* crosshair.c - a PNG to RGBA for the crosshair image (display_settings.h
 * vc3_png_rgba): stb_image (third_party/stb, public domain or MIT), its PNG
 * decoder only, all of it static to this file. */
#include <stdlib.h>

#include "display_settings.h"

#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STBI_ONLY_PNG
#define STBI_NO_LINEAR
#define STBI_NO_HDR
#define STBI_NO_FAILURE_STRINGS
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wunused-but-set-variable"
#endif
#include "../../../third_party/stb/stb_image.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

unsigned char *vc3_png_rgba(const char *path, int *w, int *h)
{
    int n = 0;
    unsigned char *p;

    *w = *h = 0;
    p = stbi_load(path, w, h, &n, 4);
    if (p && (*w > 512 || *h > 512)) {
        stbi_image_free(p);
        p = NULL;
    }
    return p;
}
