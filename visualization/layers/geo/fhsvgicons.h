#ifndef FHSVGICONS_H
#define FHSVGICONS_H

/*
 * Icons of points on the map: SVG images (built-in icons by name, an SVG file, or SVG text), rasterized with NanoSVG
 * (external/nanosvg, header only) to RGBA pixels of a given size.
 */

#include <string>
#include <vector>

// the names of the built-in icons
std::vector<std::string> FHIconNames();

// the SVG text of a built-in icon (color: the main color, #rrggbb; empty: the color of the icon)
std::string FHIconSvg(const std::string & name, const std::string & color = "");

// RGBA pixels (size x size, rows from the top) of an icon: a built-in name, an .svg file or SVG text
bool FHRasterizeIcon(const std::string & icon, int size, const std::string & color, std::vector<unsigned char> & rgba, std::string & err);

// the shapes of an icon as paths, for vector output (PDF, SVG)
struct FHIconShape
{
    float fill[4] = {0.0f,0.0f,0.0f,0.0f};      // r, g, b, a (0 to 1); alpha 0: no fill
    float stroke[4] = {0.0f,0.0f,0.0f,0.0f};
    float stroke_width = 0.0f;                  // pixels
    bool evenodd = false;
    // paths: x0, y0, then cubic segments (c1x, c1y, c2x, c2y, x, y), in pixels with 0, 0 at the center of the icon
    std::vector<std::vector<float>> paths;
    std::vector<bool> closed;
};

// the shapes of an icon of size x size pixels (a gradient: its first color)
bool FHIconShapes(const std::string & icon, float size, const std::string & color, std::vector<FHIconShape> & shapes, std::string & err);

#endif // FHSVGICONS_H
