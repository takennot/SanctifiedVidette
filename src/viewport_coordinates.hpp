#pragma once

#include <cmath>
#include <optional>

struct ViewportPixel
{
    int x;
    int y;
};

// Convert imguis top left coordinates to opengl framebuffer pixels.
// A moved/docked viewport and high DPI framebuffer are handled the same way.
// this helper subtracts image origin, checks that result is finite & inside the image, scales relative pos into texture pixel dimensions, then flips Y because opengl.
// returns optional because some mouse coords have valid pixel
inline std::optional<ViewportPixel> viewportPixel(float mouseX, float mouseY, float originX, float originY, float logicalWidth, float logicalHeight,
                                                  int pixelWidth, int pixelHeight)
{
    if (logicalWidth <= 0 || logicalHeight <= 0 || pixelWidth <= 0 || pixelHeight <= 0)
    {
        return std::nullopt;
    }

    const float relativeX = mouseX - originX;
    const float relativeY = mouseY - originY;

    if (!std::isfinite(relativeX) || !std::isfinite(relativeY) || relativeX < 0 || relativeY < 0 || relativeX >= logicalWidth || relativeY >= logicalHeight)
    {
        return std::nullopt;
    }

    const int pixelX = static_cast<int>(relativeX * pixelWidth / logicalWidth);
    const int pixelY = pixelHeight - 1 - static_cast<int>(relativeY * pixelHeight / logicalHeight);

    return ViewportPixel{pixelX, pixelY};
}
