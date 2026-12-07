#ifndef FHCOMPARE_H
#define FHCOMPARE_H

/*
 * Comparison of maps on the map: swipe (a divider, A on one side and B on the other), lens (B in a circle around the
 * cursor), side by side (two linked panes), and the live difference of two rasters, computed on the GPU every frame
 * (B - A, percent change, ratio, categories of change, or an expression of A and B).
 *
 * The state is kept by the map widget (MapWidget::m_Compare): the map draws A and B into two render targets and puts
 * them together on the screen; for the difference it draws the values of both rasters into two float targets and a
 * shader colors their difference over the map. The interface (FHShell, ui/fhcompareui.cpp) sets the state.
 *
 * FHExpr: the expressions of the live map algebra (A, B, numbers, + - * / ^, comparisons, && || !, ? :, functions),
 * translated to GLSL for the screen and evaluated on the CPU for a saved layer, so both give the same values.
 */

#include <string>
#include <vector>
#include <map>
#include <memory>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cctype>
#include <algorithm>
#include <limits>

// --- expressions of A and B ------------------------------------------------------------------------------------------

class FHExpr
{
public:
    struct Node
    {
        enum Kind { Num, VarA, VarB, Neg, Not, Bin, Cmp, And, Or, Cond, Func } kind = Num;
        double v = 0.0;
        char op = 0;                        // + - * / ^ for Bin; < > l(<=) g(>=) = (==) n(!=) for Cmp
        std::string fn;
        std::vector<std::unique_ptr<Node>> c;
    };

    // parses the expression; false (and the reason) when it is not valid
    bool Parse(const std::string & text, std::string & err)
    {
        m_Text = text;
        m_Pos = 0;
        m_Err.clear();
        m_Root.reset();
        std::unique_ptr<Node> n = ParseCond();
        SkipWs();
        if(n && m_Err.empty() && m_Pos < m_Text.size()) Fail("unexpected '" + std::string(1,m_Text[m_Pos]) + "'");
        if(!m_Err.empty() || !n)
        {
            err = m_Err.empty()? std::string("empty expression") : m_Err;
            return false;
        }
        m_Root = std::move(n);
        return true;
    }
    bool Valid() const { return m_Root != nullptr; }
    const std::string & Text() const { return m_Text; }

    // the expression as GLSL (floats a and b), only from the parsed tree: nothing of the text is copied into it
    std::string GLSL() const { return m_Root? Emit(m_Root.get()) : std::string("0.0"); }

    double Eval(double a, double b) const { return m_Root? EvalNode(m_Root.get(),a,b) : std::nan(""); }

    // does it use A, B
    bool Uses(char var) const { return m_Root && UsesNode(m_Root.get(),var); }

private:
    std::string m_Text, m_Err;
    size_t m_Pos = 0;
    std::unique_ptr<Node> m_Root;

    void Fail(const std::string & s) { if(m_Err.empty()) m_Err = s + " (at " + std::to_string(m_Pos + 1) + ")"; }
    void SkipWs() { while(m_Pos < m_Text.size() && std::isspace((unsigned char)(m_Text[m_Pos]))) m_Pos++; }
    bool Eat(const char * t)
    {
        SkipWs();
        size_t n = std::char_traits<char>::length(t);
        if(m_Text.compare(m_Pos,n,t) == 0) { m_Pos += n; return true; }
        return false;
    }
    static std::unique_ptr<Node> Make(Node::Kind k) { auto n = std::make_unique<Node>(); n->kind = k; return n; }

    std::unique_ptr<Node> ParseCond()
    {
        std::unique_ptr<Node> c = ParseOr();
        if(!c) return nullptr;
        if(Eat("?"))
        {
            std::unique_ptr<Node> x = ParseCond();
            if(!Eat(":")) { Fail("':' expected"); return nullptr; }
            std::unique_ptr<Node> y = ParseCond();
            if(!x || !y) return nullptr;
            auto n = Make(Node::Cond);
            n->c.push_back(std::move(c)); n->c.push_back(std::move(x)); n->c.push_back(std::move(y));
            return n;
        }
        return c;
    }
    std::unique_ptr<Node> ParseOr()
    {
        std::unique_ptr<Node> a = ParseAnd();
        while(a && Eat("||"))
        {
            std::unique_ptr<Node> b = ParseAnd();
            if(!b) return nullptr;
            auto n = Make(Node::Or); n->c.push_back(std::move(a)); n->c.push_back(std::move(b)); a = std::move(n);
        }
        return a;
    }
    std::unique_ptr<Node> ParseAnd()
    {
        std::unique_ptr<Node> a = ParseCmp();
        while(a && Eat("&&"))
        {
            std::unique_ptr<Node> b = ParseCmp();
            if(!b) return nullptr;
            auto n = Make(Node::And); n->c.push_back(std::move(a)); n->c.push_back(std::move(b)); a = std::move(n);
        }
        return a;
    }
    std::unique_ptr<Node> ParseCmp()
    {
        std::unique_ptr<Node> a = ParseAdd();
        if(!a) return nullptr;
        char op = 0;
        if(Eat("<=")) op = 'l'; else if(Eat(">=")) op = 'g'; else if(Eat("==")) op = '='; else if(Eat("!=")) op = 'n';
        else if(Eat("<")) op = '<'; else if(Eat(">")) op = '>';
        if(op == 0) return a;
        std::unique_ptr<Node> b = ParseAdd();
        if(!b) return nullptr;
        auto n = Make(Node::Cmp); n->op = op; n->c.push_back(std::move(a)); n->c.push_back(std::move(b));
        return n;
    }
    std::unique_ptr<Node> ParseAdd()
    {
        std::unique_ptr<Node> a = ParseMul();
        while(a)
        {
            char op = 0;
            if(Eat("+")) op = '+'; else if(Eat("-")) op = '-';
            if(op == 0) break;
            std::unique_ptr<Node> b = ParseMul();
            if(!b) return nullptr;
            auto n = Make(Node::Bin); n->op = op; n->c.push_back(std::move(a)); n->c.push_back(std::move(b)); a = std::move(n);
        }
        return a;
    }
    std::unique_ptr<Node> ParseMul()
    {
        std::unique_ptr<Node> a = ParseUnary();
        while(a)
        {
            char op = 0;
            if(Eat("*")) op = '*'; else if(Eat("/")) op = '/';
            if(op == 0) break;
            std::unique_ptr<Node> b = ParseUnary();
            if(!b) return nullptr;
            auto n = Make(Node::Bin); n->op = op; n->c.push_back(std::move(a)); n->c.push_back(std::move(b)); a = std::move(n);
        }
        return a;
    }
    std::unique_ptr<Node> ParseUnary()
    {
        if(Eat("-"))
        {
            std::unique_ptr<Node> x = ParseUnary();
            if(!x) return nullptr;
            auto n = Make(Node::Neg); n->c.push_back(std::move(x)); return n;
        }
        SkipWs();
        if(m_Pos < m_Text.size() && m_Text[m_Pos] == '!' && !(m_Pos + 1 < m_Text.size() && m_Text[m_Pos + 1] == '='))
        {
            m_Pos++;
            std::unique_ptr<Node> x = ParseUnary();
            if(!x) return nullptr;
            auto n = Make(Node::Not); n->c.push_back(std::move(x)); return n;
        }
        return ParsePow();
    }
    std::unique_ptr<Node> ParsePow()
    {
        std::unique_ptr<Node> a = ParsePrimary();
        if(a && Eat("^"))
        {
            std::unique_ptr<Node> b = ParseUnary();
            if(!b) return nullptr;
            auto n = Make(Node::Bin); n->op = '^'; n->c.push_back(std::move(a)); n->c.push_back(std::move(b)); return n;
        }
        return a;
    }
    static int Arity(const std::string & f)
    {
        static const std::map<std::string,int> fs = {{"abs",1},{"sqrt",1},{"log",1},{"log10",1},{"exp",1},{"floor",1},
            {"ceil",1},{"round",1},{"sign",1},{"min",2},{"max",2},{"pow",2},{"clamp",3}};
        auto it = fs.find(f);
        return it == fs.end()? -1 : it->second;
    }
    std::unique_ptr<Node> ParsePrimary()
    {
        SkipWs();
        if(m_Pos >= m_Text.size()) { Fail("a value expected"); return nullptr; }
        char ch = m_Text[m_Pos];
        if(ch == '(')
        {
            m_Pos++;
            std::unique_ptr<Node> x = ParseCond();
            if(!x) return nullptr;
            if(!Eat(")")) { Fail("')' expected"); return nullptr; }
            return x;
        }
        if(std::isdigit((unsigned char)(ch)) || ch == '.')
        {
            const char * s = m_Text.c_str() + m_Pos;
            char * end = nullptr;
            double v = std::strtod(s,&end);
            if(end == s) { Fail("a number expected"); return nullptr; }
            m_Pos += (size_t)(end - s);
            auto n = Make(Node::Num); n->v = v; return n;
        }
        if(std::isalpha((unsigned char)(ch)))
        {
            size_t p0 = m_Pos;
            while(m_Pos < m_Text.size() && (std::isalnum((unsigned char)(m_Text[m_Pos])) || m_Text[m_Pos] == '_')) m_Pos++;
            std::string id = m_Text.substr(p0,m_Pos - p0);
            if(id == "A" || id == "a") return Make(Node::VarA);
            if(id == "B" || id == "b") return Make(Node::VarB);
            int ar = Arity(id);
            if(ar < 0) { m_Pos = p0; Fail("unknown name '" + id + "' (A, B and abs sqrt log log10 exp floor ceil round sign min max pow clamp)"); return nullptr; }
            if(!Eat("(")) { Fail("'(' expected after " + id); return nullptr; }
            auto n = Make(Node::Func);
            n->fn = id;
            for(int i = 0; i < ar; i++)
            {
                if(i > 0 && !Eat(",")) { Fail("',' expected in " + id); return nullptr; }
                std::unique_ptr<Node> x = ParseCond();
                if(!x) return nullptr;
                n->c.push_back(std::move(x));
            }
            if(!Eat(")")) { Fail("')' expected after the arguments of " + id); return nullptr; }
            return n;
        }
        Fail("unexpected '" + std::string(1,ch) + "'");
        return nullptr;
    }

    static std::string Lit(double v)
    {
        if(!std::isfinite(v)) v = 0.0;
        char b[64];
        std::snprintf(b,sizeof(b),"%.9e",v);
        return std::string("(") + b + ")";
    }
    static std::string Emit(const Node * n)
    {
        auto e = [](const std::unique_ptr<Node> & x){ return Emit(x.get()); };
        switch(n->kind)
        {
            case Node::Num: return Lit(n->v);
            case Node::VarA: return "a";
            case Node::VarB: return "b";
            case Node::Neg: return "(-" + e(n->c[0]) + ")";
            case Node::Not: return "((" + e(n->c[0]) + ") == 0.0? 1.0 : 0.0)";
            case Node::Bin:
                if(n->op == '^') return "pow(" + e(n->c[0]) + "," + e(n->c[1]) + ")";
                return "(" + e(n->c[0]) + " " + std::string(1,n->op) + " " + e(n->c[1]) + ")";
            case Node::Cmp:
            {
                std::string op = n->op == 'l'? "<=" : n->op == 'g'? ">=" : n->op == '='? "==" : n->op == 'n'? "!=" : std::string(1,n->op);
                return "((" + e(n->c[0]) + " " + op + " " + e(n->c[1]) + ")? 1.0 : 0.0)";
            }
            case Node::And: return "(((" + e(n->c[0]) + ") != 0.0 && (" + e(n->c[1]) + ") != 0.0)? 1.0 : 0.0)";
            case Node::Or: return "(((" + e(n->c[0]) + ") != 0.0 || (" + e(n->c[1]) + ") != 0.0)? 1.0 : 0.0)";
            case Node::Cond: return "((" + e(n->c[0]) + ") != 0.0? (" + e(n->c[1]) + ") : (" + e(n->c[2]) + "))";
            case Node::Func:
            {
                std::string f = n->fn == "log10"? std::string("fh_log10") : n->fn;
                std::string s = f + "(";
                for(size_t i = 0; i < n->c.size(); i++) s += (i? "," : "") + e(n->c[i]);
                return s + ")";
            }
        }
        return "0.0";
    }
    static double EvalNode(const Node * n, double a, double b)
    {
        auto e = [a,b](const std::unique_ptr<Node> & x){ return EvalNode(x.get(),a,b); };
        switch(n->kind)
        {
            case Node::Num: return n->v;
            case Node::VarA: return a;
            case Node::VarB: return b;
            case Node::Neg: return -e(n->c[0]);
            case Node::Not: return e(n->c[0]) == 0.0? 1.0 : 0.0;
            case Node::Bin:
            {
                double x = e(n->c[0]), y = e(n->c[1]);
                switch(n->op)
                {
                    case '+': return x + y;
                    case '-': return x - y;
                    case '*': return x * y;
                    case '/': return x/y;
                    case '^': return std::pow(x,y);
                }
                return std::nan("");
            }
            case Node::Cmp:
            {
                double x = e(n->c[0]), y = e(n->c[1]);
                bool r = n->op == '<'? x < y : n->op == '>'? x > y : n->op == 'l'? x <= y : n->op == 'g'? x >= y : n->op == '='? x == y : x != y;
                return r? 1.0 : 0.0;
            }
            case Node::And: return (e(n->c[0]) != 0.0 && e(n->c[1]) != 0.0)? 1.0 : 0.0;
            case Node::Or: return (e(n->c[0]) != 0.0 || e(n->c[1]) != 0.0)? 1.0 : 0.0;
            case Node::Cond: return e(n->c[0]) != 0.0? e(n->c[1]) : e(n->c[2]);
            case Node::Func:
            {
                const std::string & f = n->fn;
                double x = e(n->c[0]);
                if(f == "abs") return std::fabs(x);
                if(f == "sqrt") return std::sqrt(x);
                if(f == "log") return std::log(x);
                if(f == "log10") return std::log10(x);
                if(f == "exp") return std::exp(x);
                if(f == "floor") return std::floor(x);
                if(f == "ceil") return std::ceil(x);
                if(f == "round") return std::round(x);
                if(f == "sign") return x > 0.0? 1.0 : (x < 0.0? -1.0 : 0.0);
                double y = e(n->c[1]);
                if(f == "min") return std::min(x,y);
                if(f == "max") return std::max(x,y);
                if(f == "pow") return std::pow(x,y);
                if(f == "clamp") return std::min(std::max(x,y),e(n->c[2]));
                return std::nan("");
            }
        }
        return std::nan("");
    }
    static bool UsesNode(const Node * n, char var)
    {
        if((var == 'A' && n->kind == Node::VarA) || (var == 'B' && n->kind == Node::VarB)) return true;
        for(const auto & c : n->c) if(UsesNode(c.get(),var)) return true;
        return false;
    }
};

// --- the state of the comparison -------------------------------------------------------------------------------------

enum FHCompareMode { FHCMP_SWIPE = 0, FHCMP_LENS = 1, FHCMP_SIDE = 2, FHCMP_DIFF = 3 };
enum FHCompareDiff { FHCMPD_DIFF = 0, FHCMPD_PCT = 1, FHCMPD_RATIO = 2, FHCMPD_CATEGORIES = 3, FHCMPD_EXPR = 4 };

// the statistics of the difference in view (from the values on the screen: every pixel a sample)
struct FHCompareStats
{
    bool valid = false;
    size_t n = 0;                   // pixels with a value
    size_t n_up = 0, n_down = 0;    // larger, smaller (beyond the threshold that hides small changes)
    double sum = 0.0, sum_up = 0.0, sum_down = 0.0;
    double max_up = 0.0, max_down = 0.0;
    double p98 = 0.0;               // of the size of the change (the automatic range)
    // categories: newly wet, no longer wet, deeper, shallower, unchanged (pixels)
    size_t cat[5] = {0,0,0,0,0};
    std::vector<int> hist;          // of the change, from -range to +range
    double hist_lo = 0.0, hist_hi = 0.0;
};

struct FHCompareState
{
    bool active = false;
    int mode = FHCMP_SWIPE;
    std::string a, b;               // the layers (names)
    // swipe: the place of the divider (fraction of the width or height), vertical: a divider from top to bottom
    float split = 0.5f;
    bool vertical = true;
    // lens: radius (pixels of the widget) and center (pixels of the widget, -1: the cursor)
    float lens_r = 120.0f;
    float lens_x = -1.0f, lens_y = -1.0f;
    // the difference
    int diff = FHCMPD_DIFF;
    float hide = 0.0f;              // changes smaller than this are not shown
    bool auto_range = true;
    float range = 1.0f;             // the color range: -range .. +range (around 1 for the ratio)
    float wet = 0.05f;              // categories: wet from this value (flood: water depth in m)
    bool nodata_zero = false;       // no data counts as 0 (dry), as for water depths
    float opacity = 0.85f;
    std::string expr = "B - A";
    std::string expr_err;
    std::string unit;               // of the values, for the statistics (m: volumes)
    // the layers in the panes (swipe, lens, side by side): layer UID -> 0 both, 1 only A, 2 only B
    std::map<size_t,int> pane;
    FHCompareStats stats;
    bool stats_dirty = true;
    double stats_time = -1e30;
    std::string note;               // why the difference is not shown (set by the map)
    size_t version = 0;             // changes with the settings (the map then computes the statistics again)

    int PaneOf(size_t uid) const
    {
        auto it = pane.find(uid);
        return it == pane.end()? 0 : it->second;
    }
};

// the statistics from the values of A and B on the screen (-1e30 or less: no value)
inline void FHCompareComputeStats(const float * va, const float * vb, size_t npx, FHCompareState & st, const FHExpr * expr)
{
    FHCompareStats r;
    std::vector<float> mag;
    std::vector<float> dv;
    mag.reserve(npx/4 + 16);
    dv.reserve(npx/4 + 16);
    double hide = std::max(0.0f,st.hide);
    double center = st.diff == FHCMPD_RATIO? 1.0 : 0.0;
    for(size_t i = 0; i < npx; i++)
    {
        double a = va[i], b = vb[i];
        bool na = !(a > -1e29) || !std::isfinite(a), nb = !(b > -1e29) || !std::isfinite(b);
        if(na && nb) continue;
        if(st.nodata_zero || st.diff == FHCMPD_CATEGORIES) { if(na) { a = 0.0; na = false; } if(nb) { b = 0.0; nb = false; } }
        if(st.diff == FHCMPD_CATEGORIES)
        {
            bool wa = a >= st.wet, wb = b >= st.wet;
            if(!wa && !wb) continue;
            double d = b - a;
            int k = (!wa && wb)? 0 : ((wa && !wb)? 1 : (d > hide? 2 : (d < -hide? 3 : 4)));
            r.cat[k]++;
            r.n++;
            r.sum += d;
            if(d > 0.0) { r.sum_up += d; r.max_up = std::max(r.max_up,d); }
            if(d < 0.0) { r.sum_down += d; r.max_down = std::min(r.max_down,d); }
            if((i & 3) == 0) { mag.push_back((float)(std::fabs(d))); dv.push_back((float)(d)); }
            continue;
        }
        if(na || nb) continue;
        double v;
        if(st.diff == FHCMPD_PCT) { if(std::fabs(a) < 1e-9) continue; v = (b - a)/std::fabs(a) * 100.0; }
        else if(st.diff == FHCMPD_RATIO) { if(std::fabs(a) < 1e-9) continue; v = b/a; }
        else if(st.diff == FHCMPD_EXPR) { if(!expr || !expr->Valid()) continue; v = expr->Eval(a,b); }
        else v = b - a;
        if(!std::isfinite(v)) continue;
        double d = v - center;
        r.n++;
        r.sum += d;
        if(d > hide) { r.n_up++; r.sum_up += d; r.max_up = std::max(r.max_up,d); }
        if(d < -hide) { r.n_down++; r.sum_down += d; r.max_down = std::min(r.max_down,d); }
        if((i & 3) == 0) { mag.push_back((float)(std::fabs(d))); dv.push_back((float)(d)); }
    }
    if(st.diff == FHCMPD_CATEGORIES) { r.n_up = r.cat[0] + r.cat[2]; r.n_down = r.cat[1] + r.cat[3]; }
    if(!mag.empty())
    {
        size_t k = std::min(mag.size() - 1,(size_t)(0.98 * (double)(mag.size())));
        std::nth_element(mag.begin(),mag.begin() + (long)(k),mag.end());
        r.p98 = mag[k];
    }
    double range = st.auto_range? r.p98 : st.range;
    if(!(range > 0.0)) range = 1.0;
    r.hist.assign(41,0);
    r.hist_lo = -range;
    r.hist_hi = range;
    for(float d : dv)
    {
        int bi = (int)(std::floor((d + range)/(2.0 * range) * 41.0));
        r.hist[(size_t)(std::clamp(bi,0,40))]++;
    }
    r.valid = true;
    st.stats = r;
    if(st.auto_range && r.p98 > 0.0) st.range = (float)(r.p98);
}

// --- shaders ---------------------------------------------------------------------------------------------------------

// A and B put together on the screen: swipe (divider), lens (circle) or side by side (two panes of the middle of both
// drawings); positions in pixels of the framebuffer from the top left of the map
inline const char * FHCOMPARE_COMPOSITE_FS = R""""(
#version 400
uniform sampler2D texA;
uniform sampler2D texB;
uniform int mode;
uniform vec4 vp;            // x, y (from the bottom of the framebuffer), width, height
uniform float split;        // swipe: pixels from the left (vertical divider) or from the top
uniform int vertical;
uniform vec2 lens;          // lens: center
uniform float lens_r;
uniform float px;           // pixels per pixel of the interface (line widths)
in vec2 texcoord;
out vec4 fragColor;
void main()
{
    vec2 p = vec2(gl_FragCoord.x - vp.x, vp.w - (gl_FragCoord.y - vp.y));
    vec3 col;
    vec3 ca = texture(texA, texcoord).rgb;
    vec3 cb = texture(texB, texcoord).rgb;
    if(mode == 2)
    {
        float h = 0.5 * vp.z;
        if(p.x < h) col = texture(texA, vec2(texcoord.x + 0.25, texcoord.y)).rgb;
        else col = texture(texB, vec2(texcoord.x - 0.25, texcoord.y)).rgb;
        float d = abs(p.x - h);
        if(d < 1.0 * px) col = vec3(1.0);
        else if(d < 2.0 * px) col = mix(col, vec3(0.1,0.12,0.16), 0.6);
    }else if(mode == 1)
    {
        float d = distance(p, lens);
        col = d < lens_r? cb : ca;
        float e = abs(d - lens_r);
        if(e < 1.25 * px) col = vec3(1.0);
        else if(e < 2.5 * px) col = mix(col, vec3(0.1,0.12,0.16), 0.6);
    }else
    {
        float q = vertical == 1? p.x : p.y;
        col = q > split? cb : ca;
        float d = abs(q - split);
        if(d < 1.0 * px) col = vec3(1.0);
        else if(d < 2.0 * px) col = mix(col, vec3(0.1,0.12,0.16), 0.6);
    }
    fragColor = vec4(col, 1.0);
}
)"""";

// the difference of the values of A and B (float targets, -1e30: no value), colored over the map; //FHEXPR is replaced by
// the expression of the expression mode
inline const char * FHCOMPARE_DIFF_FS = R""""(
#version 400
uniform sampler2D rawA;
uniform sampler2D rawB;
uniform int mode;           // 0 B - A, 1 percent, 2 ratio, 3 categories, 4 expression
uniform float range;
uniform float hide;
uniform float wet;
uniform int nodata_zero;
uniform float opacity;
in vec2 texcoord;
out vec4 fragColor;
float fh_log10(float x) { return log(x) / log(10.0); }
float fh_expr(float a, float b) { return //FHEXPR; }
vec3 diverging(float t)
{
    vec3 c0 = vec3(0.969, 0.969, 0.969);
    if(t >= 0.0)
    {
        vec3 c1 = vec3(0.957, 0.647, 0.510), c2 = vec3(0.698, 0.094, 0.169);
        return t < 0.5? mix(c0, c1, t * 2.0) : mix(c1, c2, (t - 0.5) * 2.0);
    }
    vec3 c1 = vec3(0.573, 0.773, 0.871), c2 = vec3(0.129, 0.400, 0.675);
    float s = -t;
    return s < 0.5? mix(c0, c1, s * 2.0) : mix(c1, c2, (s - 0.5) * 2.0);
}
void main()
{
    float a = texture(rawA, texcoord).r;
    float b = texture(rawB, texcoord).r;
    bool na = !(a > -1e29), nb = !(b > -1e29);
    if(na && nb) discard;
    if(nodata_zero == 1 || mode == 3)
    {
        if(na) { a = 0.0; na = false; }
        if(nb) { b = 0.0; nb = false; }
    }
    vec3 col;
    float al = opacity;
    if(mode == 3)
    {
        bool wa = a >= wet, wb = b >= wet;
        if(!wa && !wb) discard;
        float d = b - a;
        if(!wa && wb) col = vec3(0.843, 0.188, 0.122);          // newly wet
        else if(wa && !wb) col = vec3(0.169, 0.549, 0.745);     // no longer wet
        else if(d > hide) col = vec3(0.988, 0.553, 0.349);      // deeper
        else if(d < -hide) col = vec3(0.569, 0.749, 0.859);     // shallower
        else { col = vec3(0.70, 0.70, 0.70); al *= 0.6; }       // about the same
    }else
    {
        if(na || nb) discard;
        float v;
        if(mode == 1) { if(abs(a) < 1e-9) discard; v = (b - a) / abs(a) * 100.0; }
        else if(mode == 2) { if(abs(a) < 1e-9) discard; v = b / a; }
        else if(mode == 4) { v = fh_expr(a, b); }
        else v = b - a;
        if(isnan(v) || isinf(v)) discard;
        float d = v - (mode == 2? 1.0 : 0.0);
        if(abs(d) <= hide) discard;
        col = diverging(clamp(d / max(range, 1e-12), -1.0, 1.0));
    }
    fragColor = vec4(col, al);
}
)"""";

inline std::string FHCompareDiffShader(const FHExpr * expr)
{
    std::string fs = FHCOMPARE_DIFF_FS;
    std::string e = (expr && expr->Valid())? expr->GLSL() : std::string("b - a");
    size_t p = fs.find("//FHEXPR");
    if(p != std::string::npos) fs.replace(p,8,e);
    return fs;
}

#endif // FHCOMPARE_H
