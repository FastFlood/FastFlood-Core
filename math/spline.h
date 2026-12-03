#ifndef FH_SPLINE_H
#define FH_SPLINE_H

/*
 * Interpolation of a function of one variable through points with piecewise polynomials (FHSpline, also as spline)
 *
 * The points x are strictly increasing (at least 3). Between x_i and x_i+1 the function is
 *     f(x) = y_i + b_i t + c_i t^2 + d_i t^3,  t = x - x_i
 * with the coefficients of one of three kinds:
 *  - linear            straight lines between the points (c = d = 0),
 *  - cspline           the cubic spline that is twice continuously differentiable: the second derivatives at the
 *                      points (2 c_i) follow from a tridiagonal system of equations,
 *  - cspline_hermite   the local cubic Hermite spline (once continuously differentiable): the slopes at the points
 *                      are the 3-point finite differences of the neighbours.
 * The ends take a condition on the first or the second derivative (second_deriv 0, the natural spline, by default).
 * Beyond the points the function continues as a parabola of the last coefficients (left: c_0 unless the first
 * derivative is given there, then a line; right: the slope at x_n-1 and c_n-1).
 * make_monotonic() lowers the slopes at the points where needed so that each piece is monotonic where the points are
 * (this gives up the continuity of the second derivative).
 */

#include <cstdio>
#include <cassert>
#include <cmath>
#include <vector>
#include <algorithm>
#include <sstream>
#include <string>

class FHSpline
{
public:

    enum spline_type
    {
        linear = 10,
        cspline = 30,
        cspline_hermite = 31
    };

    // the kind of condition at an end: the value of the first or of the second derivative there
    enum bd_type
    {
        first_deriv = 1,
        second_deriv = 2
    };

    FHSpline() = default;

    FHSpline(const std::vector<double> & x, const std::vector<double> & y, spline_type type = cspline, bool monotonic = false,
             bd_type left = second_deriv, double left_value = 0.0, bd_type right = second_deriv, double right_value = 0.0)
        : m_Type(type), m_Left(left), m_Right(right), m_LeftValue(left_value), m_RightValue(right_value)
    {
        set_points(x,y,m_Type);
        if(monotonic)
        {
            make_monotonic();
        }
    }

    // the conditions at the ends; before set_points
    void set_boundary(bd_type left, double left_value, bd_type right, double right_value)
    {
        assert(m_X.empty());
        m_Left = left;
        m_Right = right;
        m_LeftValue = left_value;
        m_RightValue = right_value;
    }

    // the points (x strictly increasing) and the kind of the spline
    void set_points(const std::vector<double> & x, const std::vector<double> & y, spline_type type = cspline)
    {
        assert(x.size() == y.size());
        assert(x.size() > 2);
        m_Type = type;
        m_Monotonic = false;
        m_X = x;
        m_Y = y;
        int n = (int)(x.size());
        for(int i = 0; i + 1 < n; i++)
        {
            assert(m_X[i] < m_X[i + 1]);
        }
        if(type == linear)
        {
            FitLinear(n);
        }else if(type == cspline)
        {
            FitCubic(n);
        }else if(type == cspline_hermite)
        {
            FitHermite(n);
        }else
        {
            assert(false);
        }
        m_C0 = (m_Left == first_deriv)? 0.0 : m_C[0];
    }

    // lowers the slopes at the points so that the pieces are monotonic where the points are; true when anything changed
    bool make_monotonic()
    {
        assert(m_X.size() == m_Y.size());
        assert(m_X.size() == m_B.size());
        assert(m_X.size() > 2);
        bool changed = false;
        int n = (int)(m_X.size());
        //no slope against the direction of the points around a point
        for(int i = 0; i < n; i++)
        {
            double yl = m_Y[std::max(i - 1,0)];
            double yr = m_Y[std::min(i + 1,n - 1)];
            bool rising = yl <= m_Y[i] && m_Y[i] <= yr;
            bool falling = yl >= m_Y[i] && m_Y[i] >= yr;
            if((rising && m_B[i] < 0.0) || (falling && m_B[i] > 0.0))
            {
                changed = true;
                m_B[i] = 0.0;
            }
        }
        //per piece: flat when the points are level, else the slopes within 3 times the mean slope (a sufficient condition
        //for a monotonic cubic: sqrt(b_i^2 + b_i+1^2) <= 3 |mean|)
        for(int i = 0; i + 1 < n; i++)
        {
            double mean = (m_Y[i + 1] - m_Y[i])/(m_X[i + 1] - m_X[i]);
            if(mean == 0.0 && (m_B[i] != 0.0 || m_B[i + 1] != 0.0))
            {
                changed = true;
                m_B[i] = 0.0;
                m_B[i + 1] = 0.0;
            }else if((mean > 0.0 && m_B[i] >= 0.0 && m_B[i + 1] >= 0.0) || (mean < 0.0 && m_B[i] <= 0.0 && m_B[i + 1] <= 0.0))
            {
                double ratio = std::sqrt(m_B[i] * m_B[i] + m_B[i + 1] * m_B[i + 1])/std::fabs(mean);
                if(ratio > 3.0)
                {
                    changed = true;
                    double f = 3.0/ratio;
                    m_B[i] *= f;
                    m_B[i + 1] *= f;
                }
            }
        }
        if(changed)
        {
            CubicFromSlopes();
            m_Monotonic = true;
        }
        return changed;
    }

    // the value at x
    double operator()(double x) const
    {
        size_t n = m_X.size();
        size_t i = Piece(x);
        double t = x - m_X[i];
        if(x < m_X[0])
        {
            return (m_C0 * t + m_B[0]) * t + m_Y[0];
        }
        if(x > m_X[n - 1])
        {
            return (m_C[n - 1] * t + m_B[n - 1]) * t + m_Y[n - 1];
        }
        return ((m_D[i] * t + m_C[i]) * t + m_B[i]) * t + m_Y[i];
    }

    // the derivative of an order (1, 2, 3; higher orders are 0) at x
    double deriv(int order, double x) const
    {
        assert(order > 0);
        size_t n = m_X.size();
        size_t i = Piece(x);
        double t = x - m_X[i];
        if(x < m_X[0])
        {
            if(order == 1) return 2.0 * m_C0 * t + m_B[0];
            if(order == 2) return 2.0 * m_C0;
            return 0.0;
        }
        if(x > m_X[n - 1])
        {
            if(order == 1) return 2.0 * m_C[n - 1] * t + m_B[n - 1];
            if(order == 2) return 2.0 * m_C[n - 1];
            return 0.0;
        }
        if(order == 1) return (3.0 * m_D[i] * t + 2.0 * m_C[i]) * t + m_B[i];
        if(order == 2) return 6.0 * m_D[i] * t + 2.0 * m_C[i];
        if(order == 3) return 6.0 * m_D[i];
        return 0.0;
    }

    std::vector<double> get_x() const { return m_X; }
    std::vector<double> get_y() const { return m_Y; }
    double get_x_min() const { assert(!m_X.empty()); return m_X.front(); }
    double get_x_max() const { assert(!m_X.empty()); return m_X.back(); }

    // the kind and the end conditions, as text
    std::string info() const
    {
        std::stringstream ss;
        ss << "type " << m_Type << ", left boundary deriv " << m_Left << " = " << m_LeftValue << ", right boundary deriv " << m_Right
           << " = " << m_RightValue << std::endl;
        if(m_Monotonic)
        {
            ss << "(spline has been adjusted for piece-wise monotonicity)";
        }
        return ss.str();
    }

private:

    std::vector<double> m_X, m_Y;
    std::vector<double> m_B, m_C, m_D;     // the coefficients of the pieces, see above
    double m_C0 = 0.0;                     // c of the parabola left of the points
    spline_type m_Type = cspline;
    bd_type m_Left = second_deriv;
    bd_type m_Right = second_deriv;
    double m_LeftValue = 0.0;
    double m_RightValue = 0.0;
    bool m_Monotonic = false;

    // the index of the last point at or left of x (0 left of the points)
    size_t Piece(double x) const
    {
        long k = (long)(std::upper_bound(m_X.begin(),m_X.end(),x) - m_X.begin()) - 1;
        return (size_t)(std::max(k,0L));
    }

    void FitLinear(int n)
    {
        m_B.resize(n);
        m_C.resize(n);
        m_D.resize(n);
        for(int i = 0; i + 1 < n; i++)
        {
            m_B[i] = (m_Y[i + 1] - m_Y[i])/(m_X[i + 1] - m_X[i]);
            m_C[i] = 0.0;
            m_D[i] = 0.0;
        }
        //(the end conditions do not apply: beyond the last point the line of the last piece)
        m_B[n - 1] = m_B[n - 2];
        m_C[n - 1] = 0.0;
        m_D[n - 1] = 0.0;
    }

    // the twice differentiable cubic spline: the equations of the c_i from the continuity of the second derivative,
    // rows 0 and n-1 from the end conditions
    void FitCubic(int n)
    {
        const std::vector<double> & x = m_X;
        const std::vector<double> & y = m_Y;
        std::vector<double> lo(n,0.0), di(n,0.0), up(n,0.0), rhs(n,0.0);
        for(int i = 1; i + 1 < n; i++)
        {
            lo[i] = 1.0/3.0 * (x[i] - x[i - 1]);
            di[i] = 2.0/3.0 * (x[i + 1] - x[i - 1]);
            up[i] = 1.0/3.0 * (x[i + 1] - x[i]);
            rhs[i] = (y[i + 1] - y[i])/(x[i + 1] - x[i]) - (y[i] - y[i - 1])/(x[i] - x[i - 1]);
        }
        if(m_Left == second_deriv)
        {
            //2 c_0 = f''
            di[0] = 2.0;
            up[0] = 0.0;
            rhs[0] = m_LeftValue;
        }else if(m_Left == first_deriv)
        {
            //b_0 = f' in terms of c: (2 c_0 + c_1) h_0 = 3 ((y_1 - y_0)/h_0 - f')
            di[0] = 2.0 * (x[1] - x[0]);
            up[0] = 1.0 * (x[1] - x[0]);
            rhs[0] = 3.0 * ((y[1] - y[0])/(x[1] - x[0]) - m_LeftValue);
        }else
        {
            assert(false);
        }
        if(m_Right == second_deriv)
        {
            di[n - 1] = 2.0;
            lo[n - 1] = 0.0;
            rhs[n - 1] = m_RightValue;
        }else if(m_Right == first_deriv)
        {
            //(c_n-2 + 2 c_n-1) h = 3 (f' - (y_n-1 - y_n-2)/h)
            di[n - 1] = 2.0 * (x[n - 1] - x[n - 2]);
            lo[n - 1] = 1.0 * (x[n - 1] - x[n - 2]);
            rhs[n - 1] = 3.0 * (m_RightValue - (y[n - 1] - y[n - 2])/(x[n - 1] - x[n - 2]));
        }else
        {
            assert(false);
        }
        m_C = SolveTridiagonal(lo,di,up,rhs);
        m_B.resize(n);
        m_D.resize(n);
        for(int i = 0; i + 1 < n; i++)
        {
            double h = x[i + 1] - x[i];
            m_D[i] = 1.0/3.0 * (m_C[i + 1] - m_C[i])/h;
            m_B[i] = (y[i + 1] - y[i])/h - 1.0/3.0 * (2.0 * m_C[i] + m_C[i + 1]) * h;
        }
        //right of the points: the slope at the last point, no cubic term (and a line when the slope is given there)
        double h = x[n - 1] - x[n - 2];
        m_D[n - 1] = 0.0;
        m_B[n - 1] = 3.0 * m_D[n - 2] * h * h + 2.0 * m_C[n - 2] * h + m_B[n - 2];
        if(m_Right == first_deriv)
        {
            m_C[n - 1] = 0.0;
        }
    }

    // the tridiagonal system (lo: below the diagonal, di: the diagonal, up: above it): each row scaled to a diagonal
    // of 1, then eliminated downwards without pivoting, then substituted back
    static std::vector<double> SolveTridiagonal(std::vector<double> lo, std::vector<double> di, std::vector<double> up,
                                                const std::vector<double> & rhs)
    {
        int n = (int)(di.size());
        std::vector<double> scale(n);
        for(int i = 0; i < n; i++)
        {
            assert(di[i] != 0.0);
            scale[i] = 1.0/di[i];
            if(i > 0) lo[i] *= scale[i];
            if(i + 1 < n) up[i] *= scale[i];
            di[i] = 1.0;
        }
        for(int i = 1; i < n; i++)
        {
            assert(di[i - 1] != 0.0);
            double m = -lo[i]/di[i - 1];
            lo[i] = -m;
            di[i] = di[i] + m * up[i - 1];
        }
        std::vector<double> z(n), c(n);
        for(int i = 0; i < n; i++)
        {
            double s = 0.0;
            if(i > 0) s += lo[i] * z[i - 1];
            z[i] = (rhs[i] * scale[i]) - s;
        }
        for(int i = n - 1; i >= 0; i--)
        {
            double s = 0.0;
            if(i + 1 < n) s += up[i] * c[i + 1];
            c[i] = (z[i] - s)/di[i];
        }
        return c;
    }

    // the local cubic Hermite spline: the slopes are the 3-point finite differences, at the ends from the conditions
    void FitHermite(int n)
    {
        m_B.resize(n);
        m_C.resize(n);
        m_D.resize(n);
        for(int i = 1; i + 1 < n; i++)
        {
            double h = m_X[i + 1] - m_X[i];
            double hl = m_X[i] - m_X[i - 1];
            m_B[i] = -h/(hl * (hl + h)) * m_Y[i - 1] + (h - hl)/(hl * h) * m_Y[i] + hl/(h * (hl + h)) * m_Y[i + 1];
        }
        if(m_Left == first_deriv)
        {
            m_B[0] = m_LeftValue;
        }else if(m_Left == second_deriv)
        {
            double h = m_X[1] - m_X[0];
            m_B[0] = 0.5 * (-m_B[1] - 0.5 * m_LeftValue * h + 3.0 * (m_Y[1] - m_Y[0])/h);
        }else
        {
            assert(false);
        }
        if(m_Right == first_deriv)
        {
            m_B[n - 1] = m_RightValue;
            m_C[n - 1] = 0.0;
        }else if(m_Right == second_deriv)
        {
            double h = m_X[n - 1] - m_X[n - 2];
            m_B[n - 1] = 0.5 * (-m_B[n - 2] + 0.5 * m_RightValue * h + 3.0 * (m_Y[n - 1] - m_Y[n - 2])/h);
            m_C[n - 1] = 0.5 * m_RightValue;
        }else
        {
            assert(false);
        }
        m_D[n - 1] = 0.0;
        CubicFromSlopes();
    }

    // c_i and d_i of the pieces from the values and the slopes b_i at their ends
    void CubicFromSlopes()
    {
        assert(m_X.size() == m_Y.size());
        assert(m_X.size() == m_B.size());
        assert(m_X.size() > 2);
        size_t n = m_B.size();
        if(m_C.size() != n) m_C.resize(n);
        if(m_D.size() != n) m_D.resize(n);
        for(size_t i = 0; i + 1 < n; i++)
        {
            double h = m_X[i + 1] - m_X[i];
            m_C[i] = (3.0 * (m_Y[i + 1] - m_Y[i])/h - (2.0 * m_B[i] + m_B[i + 1]))/h;
            m_D[i] = ((m_B[i + 1] - m_B[i])/(3.0 * h) - 2.0/3.0 * m_C[i])/h;
        }
        m_C0 = (m_Left == first_deriv)? 0.0 : m_C[0];
    }
};

// (the name of the spline in the code that uses it)
using spline = FHSpline;

#endif // FH_SPLINE_H
