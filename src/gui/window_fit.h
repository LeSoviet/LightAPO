#pragma once

#include <algorithm>
#include <cmath>

// How the page uses the size of the window. More room shows more. With less room than the
// design needs, everything gets smaller, down to kSmallest of its normal size.

static const int kBaseW = 1120, kBaseH = 728; // logical pixels that the design needs
static const float kSmallest = 0.8f;

struct PageFit {
    float scale; // real pixels for each logical one
    int w, h;    // logical
};

// "dpi_scale" is the one of the screen: 1.25 at 125 %.
inline PageFit fit_page_to(int client_w, int client_h, float dpi_scale)
{
    float scale = dpi_scale;
    if (client_w < std::lround(kBaseW * dpi_scale))
        scale = std::min(scale, (float)client_w / kBaseW);
    if (client_h < std::lround(kBaseH * dpi_scale))
        scale = std::min(scale, (float)client_h / kBaseH);
    return { scale, std::max(kBaseW, (int)(client_w / scale + 0.01f)), std::max(kBaseH, (int)(client_h / scale + 0.01f)) };
}
