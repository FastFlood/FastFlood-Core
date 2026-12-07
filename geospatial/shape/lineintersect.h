#ifndef LINE_INTERSECTIONS_H
#define LINE_INTERSECTIONS_H

#include "../util/lsm_vector2.h"
#include "../shape/boundingbox.h"
#include <optional>
#include <utility>

// NOTE:
//   This header assumes that the following types are defined elsewhere:
//     - LSMVector2: a type with public members 'x' and 'y' (e.g., of type double or float).
//     - BoundingBox: a type that provides the following member functions:
//            double GetMinX() const;
//            double GetMaxX() const;
//            double GetMinY() const;
//            double GetMaxY() const;

namespace Geometry {

  // Returns the intersection point of two infinite lines:
  //    Line1: from point A to B
  //    Line2: from point C to D
  // If the lines are parallel (or coincident) then std::nullopt is returned.
  inline std::optional<LSMVector2> LineIntersect(const LSMVector2& A,
                                                 const LSMVector2& B,
                                                 const LSMVector2& C,
                                                 const LSMVector2& D)
  {
      // Compute the denominator of the intersection formulas
      double denominator = (B.x - A.x) * (D.y - C.y) - (B.y - A.y) * (D.x - C.x);

      if (denominator == 0) {
          // Lines are parallel or coincident: no unique intersection point.
          return std::nullopt;
      }

      // Compute the parameter 't' on line AB at which the intersection occurs.
      double t = ((C.x - A.x) * (D.y - C.y) - (C.y - A.y) * (D.x - C.x)) / denominator;

      // Compute the intersection point.
      LSMVector2 intersection { static_cast<float>(A.x + t * (B.x - A.x)),
                                static_cast<float>(A.y + t * (B.y - A.y)) };
      return intersection;
  }

  // Clips the line segment (p1 to p2) to lie within the specified BoundingBox.
  // This uses a Liang-Barsky style algorithm.
  // Returns an optional pair of points:
  //   - If there is an intersection, the pair defines the endpoints of the segment
  //     inside the box.
  //   - If the line does not cross the box, std::nullopt is returned.
  inline std::optional<std::pair<LSMVector2, LSMVector2>>
  LineBoxIntersect(const LSMVector2& p1,
                   const LSMVector2& p2,
                   const BoundingBox& box)
  {
      double t0 = 0.0, t1 = 1.0;
      double dx = p2.x - p1.x;
      double dy = p2.y - p1.y;

      // The lambda 'clip' updates the [t0, t1] interval based on the edge.
      auto clip = [&](double p, double q) -> bool {
          if (p == 0) {
              // Line is parallel to this boundary.
              // If q < 0, the line is outside the boundary.
              return (q >= 0);
          }
          double r = q / p;
          if (p < 0) {
              if (r > t1)
                  return false;
              if (r > t0)
                  t0 = r;
          } else { // p > 0
              if (r < t0)
                  return false;
              if (r < t1)
                  t1 = r;
          }
          return true;
      };

      // Left boundary: x >= box.GetMinX()
      if (!clip(-dx, p1.x - box.GetMinX()))
          return std::nullopt;
      // Right boundary: x <= box.GetMaxX()
      if (!clip(dx, box.GetMaxX() - p1.x))
          return std::nullopt;
      // Bottom boundary: y >= box.GetMinY()
      if (!clip(-dy, p1.y - box.GetMinY()))
          return std::nullopt;
      // Top boundary: y <= box.GetMaxY()
      if (!clip(dy, box.GetMaxY() - p1.y))
          return std::nullopt;

      // If we reach here, the line (or its extension) intersects the box.
      // Compute the new endpoints using the parameters t0 and t1.
      LSMVector2 newP1 { static_cast<float>(p1.x + t0 * dx), static_cast<float>(p1.y + t0 * dy) };
      LSMVector2 newP2 { static_cast<float>(p1.x + t1 * dx), static_cast<float>(p1.y + t1 * dy) };

      return std::make_optional(std::make_pair(newP1, newP2));
  }

} // namespace Geometry

#endif // LINE_INTERSECTIONS_H
