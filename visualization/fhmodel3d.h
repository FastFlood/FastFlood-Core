#ifndef FHMODEL3D_H
#define FHMODEL3D_H

/*
 * 3D models as glTF 2.0 (.glb binary, .gltf text), read and written with tinygltf (external/tinygltf, header only,
 * MIT) in fhmodel3d.cpp: meshes with normals, vertex colors, a texture and a material each.
 * Coordinates of the file: metres, y up, x east, z south (glTF), around an origin; the origin, the coordinate system
 * and the vertical exaggeration are kept in the extras of the asset ("fasthazard": crs, origin, exaggeration,
 * geographic), so a model made here is read back at its place. Models from other programs are read in metres around
 * an origin that is given.
 */

#include <string>
#include <vector>
#include <cstdint>

struct FHMesh3D
{
    std::string name;
    std::vector<float> pos;               // x, y, z per vertex (the coordinates of the file)
    std::vector<float> normal;            // x, y, z per vertex (or empty)
    std::vector<float> color;             // r, g, b, a per vertex (0 to 1; or empty)
    std::vector<float> uv;                // u, v per vertex (with a texture; or empty)
    std::vector<uint32_t> index;          // triangles
    float base[4] = {1.0f,1.0f,1.0f,1.0f};// the color of the material
    float roughness = 0.9f, metallic = 0.0f;
    bool blend = false;                   // transparent (alpha of the color)
    bool double_sided = false;
    std::vector<unsigned char> png;       // a texture (PNG file in memory; or empty)
};

// where a model is: the origin of its coordinates in those of a map
struct FHGeoRef3D
{
    std::string crs;                      // WKT
    double x0 = 0.0, y0 = 0.0, z0 = 0.0;  // the origin (coordinates of the map; z in m)
    double exaggeration = 1.0;            // of heights
    bool geographic = false;              // the map in degrees: metres per degree below
    double mx = 1.0, my = 1.0;            // metres per unit of x and y of the map
    bool known = false;                   // read from the file
};

struct FHModel3D
{
    std::vector<FHMesh3D> meshes;
    FHGeoRef3D geo;
    std::string generator = "FastHazard";
};

// a triangle of a model that was read, in the coordinates of the file (after the transforms of its nodes)
struct FHTriangle3D
{
    float p[9];
};

// writes a model (.glb: binary, else text with the data in it)
bool FHWriteGltf(const FHModel3D & m, const std::string & path, std::string & err);

// reads the triangles of all meshes of the default scene (and the place of the model, when it has one)
bool FHReadGltf(const std::string & path, std::vector<FHTriangle3D> & tris, FHGeoRef3D & geo, std::string & err);

#endif // FHMODEL3D_H
