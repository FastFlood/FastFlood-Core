#ifndef PROJTOOLS_H
#define PROJTOOLS_H

#include <cmath>
#include <iostream>
#include "geoprojection.h"
#include "geocoordtransform.h"

/**
 * Compute the area of a rectangular domain (in km²) given its upper-left and bottom-right coordinates.
 *
 * If all coordinates are within ±360, they are assumed to be in WGS84 geographic degrees (lon/lat).
 * In that case, we project them to Web Mercator (meters) using Proj.4, and compute:
 *     area_m2 = |x_br - x_ul| * |y_ul - y_br|
 *
 * Otherwise, the inputs are assumed to already be in “pseudo‐Mercator” meters,
 * and we simply do:
 *     area_m2 = |brx - ulx| * |uly - bry|
 *
 * @param ulx Upper-left x (either longitude in degrees or x in meters)
 * @param uly Upper-left y (either latitude  in degrees or y in meters)
 * @param brx Bottom-right x (either longitude in degrees or x in meters)
 * @param bry Bottom-right y (either latitude  in degrees or y in meters)
 * @return Domain area in square kilometers. Returns -1 on error.
 */
inline double GetDomainSizeKMetersSquare(double ulx, double uly, double brx, double bry)
{
    // Check if inputs look like geographic degrees (|coord| <= 360)
    bool isDegrees =
        (std::fabs(ulx) <= 360.0 && std::fabs(uly) <= 360.0 &&
         std::fabs(brx) <= 360.0 && std::fabs(bry) <= 360.0);

    double area_m2 = 0.0;
    // Constants for spherical Mercator if Proj.4 is unavailable or for inverse transform:
   const double R = 6378137.0;                       // Earth radius used by Web Mercator (meters)
   const double DEG_TO_RAD = M_PI / 180.0;

   // Helper: invert Web Mercator y → latitude (radians)
   auto mercYToLat = [&](double y_m) {
       // φ = 2 * atan(exp(y/R)) – π/2
       return 2.0 * std::atan(std::exp(y_m / R)) - M_PI / 2.0;
   };

   // Variables for projected corners (meters)
  double x_ul_m = 0.0, y_ul_m = 0.0;
  double x_br_m = 0.0, y_br_m = 0.0;

  // Variables for corner latitudes (radians)
  double lat_ul_rad = 0.0, lat_br_rad = 0.0;

    if (isDegrees) {

        GeoProjection from = GeoProjection::GetFromEPSG(4326);
        GeoProjection to = GeoProjection::GetFromEPSG(3857);

        std::shared_ptr<GeoCoordTransformer> tr = GeoCoordTransformer::GetCoordTransformerSP(from,to);
        // Inputs are lon/lat in degrees.
        // Convert latitudes to radians for later midpoint calculation:
        lat_ul_rad = uly * DEG_TO_RAD;
        lat_br_rad = bry * DEG_TO_RAD;

        if(tr)
        {
            LSMVector2 p1 = tr->Transform(LSMVector2(ulx,uly));
            LSMVector2 p2 = tr->Transform(LSMVector2(brx,bry));
            // lon_ul,lat_ul now hold (x_ul, y_ul) in meters
            // lon_br,lat_br now hold (x_br, y_br) in meters
            x_ul_m = p1.x;
            y_ul_m = p1.y;
            x_br_m = p2.x;
            y_br_m = p2.y;

        }else
        {
            // Manual spherical-Mercator:
            // x = R * λ_rad
            // y = R * ln( tan(π/4 + φ_rad/2) )
            double lon_ul_rad = ulx * DEG_TO_RAD;
            double lon_br_rad = brx * DEG_TO_RAD;
            double y_ul_calc = R * std::log(std::tan(M_PI / 4.0 + lat_ul_rad / 2.0));
            double y_br_calc = R * std::log(std::tan(M_PI / 4.0 + lat_br_rad / 2.0));

            x_ul_m = R * lon_ul_rad;
            y_ul_m = y_ul_calc;
            x_br_m = R * lon_br_rad;
            y_br_m = y_br_calc;
        }


    }
    else {
        // Inputs are assumed in pseudo-Mercator meters already.
        x_ul_m = ulx;
        y_ul_m = uly;
        x_br_m = brx;
        y_br_m = bry;

        // Invert Mercator y to latitude (radians) for both corners:
        lat_ul_rad = mercYToLat(y_ul_m);
        lat_br_rad = mercYToLat(y_br_m);
    }


    // Compute raw Mercator‐space rectangle dimensions (meters)
   double width_m  = std::fabs(x_br_m - x_ul_m);
   double height_m = std::fabs(y_ul_m - y_br_m);
   double area_merc_m2 = width_m * height_m;

   // Midpoint latitude (radians)
   double lat_mid_rad = 0.5 * (lat_ul_rad + lat_br_rad);

   // Compute approximate area‐distortion correction: Mercator inflates area by 1 / cos²(φ)
   double cos_mid = std::cos(lat_mid_rad);
   double correction = cos_mid * cos_mid;  // = cos²(φ_mid)

   double area_corrected_m2 = area_merc_m2 * correction;

   // Return in km²
   return area_corrected_m2 / 1e6;
}


#include <cmath>
#include <iostream>
#include <vector>
#include <stdexcept>

/**
 * Compute the area (in km²) of a (potentially non‐self‐intersecting) polygon on a spherical Earth.
 * The vertices are given in geographic coordinates (latitude and longitude in degrees),
 * in order (either clockwise or counterclockwise).  We treat the Earth as a perfect sphere
 * of radius R = 6 371 000 m.  The algorithm below uses the spherical‐excess method:
 *
 *   1) Convert each (lat, lon) → 3D unit vector v_i on the unit sphere:
 *        lat_rad = lat_deg * π/180
 *        lon_rad = lon_deg * π/180
 *        v_i = (cos(lat_rad) * cos(lon_rad),
 *               cos(lat_rad) * sin(lon_rad),
 *               sin(lat_rad))
 *
 *   2) For each vertex i, form the two “edge‐plane normals”:
 *        a_i = v_{i–1} × v_i
 *        b_i = v_{i+1} × v_i
 *      (Here all indices are modulo n, and “×” is the 3D cross product.)
 *
 *   3) Compute the interior angle θ_i at vertex i by taking the angle between the two planes:
 *        θ_i = atan2(‖a_i × b_i‖,  a_i · b_i )
 *      which returns the angle between the two great‐circle edges meeting at v_i.
 *
 *   4) Sum all interior angles:
 *        Σθ = θ_0 + θ_1 + … + θ_{n–1}
 *
 *   5) The spherical excess is
 *        E = Σθ – (n − 2)·π
 *      (positive if the vertices are in counterclockwise order as seen from outside the sphere;
 *       if E < 0, take E := –E to get the absolute area.)
 *
 *   6) The exact area on a sphere of radius R is
 *        A = |E| · R².
 *
 *   7) Convert to km² by dividing by 10⁶.
 *
 * Note: The polygon must be simple (non‐self‐intersecting) and the vertices must be listed in order.
 *
 * @param lat_deg  A vector of latitudes in degrees.
 * @param lon_deg  A vector of longitudes in degrees.
 *                 Both vectors must have the same length ≥ 3.
 * @return         The area of the polygon on the sphere, in square kilometers.
 * @throws std::invalid_argument if lat/lon sizes differ or there are fewer than 3 vertices.
 */
inline double PolygonAreaOnSphereKM(const std::vector<double>& lat_deg,
                             const std::vector<double>& lon_deg)
{
    const size_t n = lat_deg.size();
    if (n < 3 || lon_deg.size() != n) {
        throw std::invalid_argument("Need at least 3 vertices and lat/lon size must match");
    }

    // Mean Earth radius (meters)
    constexpr double R = 6371000.0;
    const double DEG_TO_RAD = M_PI / 180.0;

    // Convert each (lat, lon) to a 3D unit vector v[i]
    struct Vec3 { double x, y, z; };
    auto toUnitVector = [&](double lat_d, double lon_d) {
        double φ = lat_d * DEG_TO_RAD;    // latitude in radians
        double λ = lon_d * DEG_TO_RAD;    // longitude in radians
        double cosφ = std::cos(φ);
        return Vec3{
            cosφ * std::cos(λ),
            cosφ * std::sin(λ),
            std::sin(φ)
        };
    };

    std::vector<Vec3> v(n);
    for (size_t i = 0; i < n; ++i) {
        v[i] = toUnitVector(lat_deg[i], lon_deg[i]);
    }

    // 3D cross product of two vectors
    auto cross = [&](const Vec3& a, const Vec3& b) -> Vec3 {
        return Vec3{
            a.y * b.z - a.z * b.y,
            a.z * b.x - a.x * b.z,
            a.x * b.y - a.y * b.x
        };
    };

    // 3D dot product of two vectors
    auto dot = [&](const Vec3& a, const Vec3& b) -> double {
        return a.x * b.x + a.y * b.y + a.z * b.z;
    };

    // 3D vector norm (length)
    auto norm = [&](const Vec3& a) -> double {
        return std::sqrt(dot(a, a));
    };

    // Sum of interior angles
    double sumAngles = 0.0;

    for (size_t i = 0; i < n; ++i) {
        size_t im1 = (i + n - 1) % n;  // index of previous vertex
        size_t ip1 = (i + 1) % n;      // index of next vertex

        // a_i = v[im1] × v[i]
        Vec3 a = cross(v[im1], v[i]);
        // b_i = v[ip1] × v[i]
        Vec3 b = cross(v[ip1], v[i]);

        // Compute angle between the two planes given by a and b:
        // θ_i = atan2(‖a × b‖,  a · b)
        Vec3 a_cross_b = cross(a, b);
        double numerator   = norm(a_cross_b);  // ‖a × b‖
        double denominator = dot(a, b);        // a · b

        double θ = std::atan2(numerator, denominator);
        sumAngles += θ;
    }

    // Spherical excess:
    double excess = sumAngles - ( (double)(n - 2) * M_PI );

    // In case the polygon was specified in clockwise order, we take absolute value
    if (excess < 0) {
        excess = -excess;
    }

    // Area on the sphere (m²)
    double area_m2 = excess * (R * R);

    // Convert to km²
    return area_m2 / 1e6;
}

// Example usage:
//
// int main() {
//     // Define a simple triangular region (lat, lon in degrees).
//     // For instance, a small triangular patch somewhere on Earth.
//     std::vector<double> lat = {  0.0,  0.0,  1.0 };
//     std::vector<double> lon = {  0.0,  1.0,  0.0 };
//
//     try {
//         double area_km2 = PolygonAreaOnSphereKM(lat, lon);
//         std::cout << "Polygon area ≈ " << area_km2 << " km²\n";
//     }
//     catch (const std::invalid_argument& e) {
//         std::cerr << "Error: " << e.what() << "\n";
//     }
//
//     return 0;
// }


#endif // PROJTOOLS_H
