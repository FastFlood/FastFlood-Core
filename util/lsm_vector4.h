//==============================================================================
//  LSMVector4
//  A lightweight 4‑component vector / quaternion implementation.
//  The class is entirely header‑only and depends only on <cmath> and <ostream>.
//  Layout is (x, y, z, w) where the first three components form the spatial
//  vector and the last holds the scalar part when used as a quaternion.
//==============================================================================
#ifndef VECTOR4_H
#define VECTOR4_H

#include "../common/defines.h"
#include <cmath>
#include <ostream>
#include "lsm_vector3.h"

class LSMVector4
{
public:
    union
    {
        struct { float x, y, z, w; };
        float data[4];
    };

    //-------------------------------------------------------------------------
    // Constructors & factories
    //-------------------------------------------------------------------------
    constexpr LSMVector4() : x(0.f), y(0.f), z(0.f), w(0.f) {}
    constexpr LSMVector4(float in_x, float in_y, float in_z, float in_w)
        : x(in_x), y(in_y), z(in_z), w(in_w) {}
    constexpr explicit LSMVector4(const LSMVector3 &v, float in_w = 0.f)
        : x(v.x), y(v.y), z(v.z), w(in_w) {}

    static constexpr LSMVector4 Zero() { return LSMVector4(0.f, 0.f, 0.f, 0.f); }
    static constexpr LSMVector4 One()  { return LSMVector4(1.f, 1.f, 1.f, 1.f); }

    //-------------------------------------------------------------------------
    // Component access helpers
    //-------------------------------------------------------------------------
    inline float       &operator[](int i)       { return data[i]; }
    inline const float &operator[](int i) const { return data[i]; }

    //-------------------------------------------------------------------------
    // Magnitude helpers
    //-------------------------------------------------------------------------
    inline double lengthSquared() const { return x * x + y * y + z * z + w * w; }
    inline double length()        const { return std::sqrt(lengthSquared()); }

    // Normalisation (in‑place & non‑destructive)
    inline void Normalize()
    {
        const double l = length();
        if (l > 0.0)
        {
            const double inv = 1.0 / l;
            x *= inv; y *= inv; z *= inv; w *= inv;
        }
    }
    inline LSMVector4 normalized() const
    {
        const double l = length();
        if (l > 0.0)
        {
            const double inv = 1.0 / l;
            return { static_cast<float>(x * inv), static_cast<float>(y * inv),
                     static_cast<float>(z * inv), static_cast<float>(w * inv) };
        }
        return LSMVector4::Zero();
    }

    inline LSMVector3 xyz() const { return { x, y, z }; }

    //-------------------------------------------------------------------------
    // Dot products & distance helpers
    //-------------------------------------------------------------------------
    static inline float VDot3(const LSMVector4 &a, const LSMVector4 &b)
    { return a.x * b.x + a.y * b.y + a.z * b.z; }

    // Full 4‑D dot product (scalar part included)
    static inline float VDot(const LSMVector4 &a, const LSMVector4 &b)
    { return a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w; }

    static inline float VDistance(const LSMVector4 &a, const LSMVector4 &b)
    { return (b - a).length(); }

    //-------------------------------------------------------------------------
    // Quaternion helpers (this vector treated as quaternion (w, x, y, z))
    //-------------------------------------------------------------------------
    // Hamilton product (quaternion multiplication)
    static inline LSMVector4 QMultiply(const LSMVector4 &a, const LSMVector4 &b)
    {
        return {
            a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z, // w
            a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, // x
            a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x, // y
            a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w  // z
        };
    }

    // Quaternion from Euler angles (roll, pitch, yaw in radians)
    static inline LSMVector4 QFromEulerAngles(double roll, double pitch, double yaw)
    {
        const double cy = std::cos(yaw * 0.5);
        const double sy = std::sin(yaw * 0.5);
        const double cp = std::cos(pitch * 0.5);
        const double sp = std::sin(pitch * 0.5);
        const double cr = std::cos(roll * 0.5);
        const double sr = std::sin(roll * 0.5);

        return {
            static_cast<float>(cr * cp * cy + sr * sp * sy), // w
            static_cast<float>(sr * cp * cy - cr * sp * sy), // x
            static_cast<float>(cr * sp * cy + sr * cp * sy), // y
            static_cast<float>(cr * cp * sy - sr * sp * cy)  // z
        };
    }

    // Quaternion from axis–angle (axis must be normalised; angle in radians)
    static inline LSMVector4 QFromAxisAngle(double ax, double ay, double az, double angle)
    {
        const double half = angle * 0.5;
        const double s    = std::sin(half);
        return LSMVector4(static_cast<float>(std::cos(half)),
                          static_cast<float>(ax * s),
                          static_cast<float>(ay * s),
                          static_cast<float>(az * s)).normalized();
    }

    // Quaternion ➜ Euler angles (roll, pitch, yaw). Returns radians.
    inline LSMVector3 ToEulerAngles() const
    {
        const double ww = x;   // scalar part
        const double xx = y;
        const double yy = z;
        const double zz = w;

        LSMVector3 angles;

        // roll (X‑axis rotation)
        const double sinr_cosp = 2.0 * (ww * xx + yy * zz);
        const double cosr_cosp = 1.0 - 2.0 * (xx * xx + yy * yy);
        angles.x = static_cast<float>(std::atan2(sinr_cosp, cosr_cosp));

        // pitch (Y‑axis rotation)
        const double sinp = 2.0 * (ww * yy - zz * xx);
        if (std::abs(sinp) >= 1.0)
            angles.y = static_cast<float>(std::copysign(M_PI_2, sinp));
        else
            angles.y = static_cast<float>(std::asin(sinp));

        // yaw (Z‑axis rotation)
        const double siny_cosp = 2.0 * (ww * zz + xx * yy);
        const double cosy_cosp = 1.0 - 2.0 * (yy * yy + zz * zz);
        angles.z = static_cast<float>(std::atan2(siny_cosp, cosy_cosp));

        return angles;
    }

    // Linear interpolation (with renormalisation)
    static inline LSMVector4 Lerp(const LSMVector4 &from, const LSMVector4 &to, float t)
    { return (from * (1.f - t) + to * t).normalized(); }

    // Spherical linear interpolation (SLERP)
    static inline LSMVector4 Slerp(const LSMVector4 &from, const LSMVector4 &to, float t)
    {
        LSMVector4 b = to;
        float cosTheta = VDot(from, to);
        if (cosTheta < 0.0f) { cosTheta = -cosTheta; b = -to; }

        // If the angle is small, fall back to lerp to avoid divide‑by‑zero
        if (cosTheta > 0.9995f) return Lerp(from, b, t);

        const float theta      = std::acos(cosTheta);
        const float sinTheta   = std::sin(theta);
        const float scaleFrom  = std::sin((1.0f - t) * theta) / sinTheta;
        const float scaleTo    = std::sin(t * theta) / sinTheta;
        return (from * scaleFrom + b * scaleTo).normalized();
    }

    //-------------------------------------------------------------------------
    // Arithmetic operators (const)
    //-------------------------------------------------------------------------
    inline LSMVector4 operator+(const LSMVector4 &rhs) const
    { return { x + rhs.x, y + rhs.y, z + rhs.z, w + rhs.w }; }
    inline LSMVector4 operator+(float s) const
    { return { x + s, y + s, z + s, w + s }; }

    inline LSMVector4 operator-(const LSMVector4 &rhs) const
    { return { x - rhs.x, y - rhs.y, z - rhs.z, w - rhs.w }; }
    inline LSMVector4 operator-(float s) const
    { return { x - s, y - s, z - s, w - s }; }

    inline LSMVector4 operator-() const { return { -x, -y, -z, -w }; }

    inline LSMVector4 operator*(const LSMVector4 &rhs) const
    { return { x * rhs.x, y * rhs.y, z * rhs.z, w * rhs.w }; }
    inline LSMVector4 operator*(float s) const
    { return { x * s, y * s, z * s, w * s }; }

    inline LSMVector4 operator/(const LSMVector4 &rhs) const
    { return { x / rhs.x, y / rhs.y, z / rhs.z, w / rhs.w }; }
    inline LSMVector4 operator/(float s) const
    { const float inv = 1.f / s; return { x * inv, y * inv, z * inv, w * inv }; }

    //-------------------------------------------------------------------------
    // Arithmetic assignment operators (in‑place)
    //-------------------------------------------------------------------------
    inline LSMVector4 &operator+=(const LSMVector4 &rhs)
    { x += rhs.x; y += rhs.y; z += rhs.z; w += rhs.w; return *this; }
    inline LSMVector4 &operator+=(float s)
    { x += s; y += s; z += s; w += s; return *this; }

    inline LSMVector4 &operator-=(const LSMVector4 &rhs)
    { x -= rhs.x; y -= rhs.y; z -= rhs.z; w -= rhs.w; return *this; }
    inline LSMVector4 &operator-=(float s)
    { x -= s; y -= s; z -= s; w -= s; return *this; }

    inline LSMVector4 &operator*=(const LSMVector4 &rhs)
    { x *= rhs.x; y *= rhs.y; z *= rhs.z; w *= rhs.w; return *this; }
    inline LSMVector4 &operator*=(float s)
    { x *= s; y *= s; z *= s; w *= s; return *this; }

    inline LSMVector4 &operator/=(const LSMVector4 &rhs)
    { x /= rhs.x; y /= rhs.y; z /= rhs.z; w /= rhs.w; return *this; }
    inline LSMVector4 &operator/=(float s)
    { const float inv = 1.f / s; x *= inv; y *= inv; z *= inv; w *= inv; return *this; }

    //-------------------------------------------------------------------------
    // Comparison operators
    //-------------------------------------------------------------------------
    inline bool operator==(const LSMVector4 &rhs) const
    { return x == rhs.x && y == rhs.y && z == rhs.z && w == rhs.w; }
    inline bool operator!=(const LSMVector4 &rhs) const { return !(*this == rhs); }

    //-------------------------------------------------------------------------
    // Friend helpers
    //-------------------------------------------------------------------------
    friend inline LSMVector4 operator*(float s, const LSMVector4 &v) { return v * s; }

    friend inline std::ostream &operator<<(std::ostream &os, const LSMVector4 &v)
    {
        os << '(' << v.x << ", " << v.y << ", " << v.z << ", " << v.w << ')';
        return os;
    }
};

#endif // VECTOR4_H
