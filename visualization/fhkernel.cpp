#include <cctype>
// the kernels of fhkernel.h: the parser, the evaluation on the CPU and the compute shaders of the GPU
#include "fhkernel.h"
#include "fhdistance.h"
#include "../model/fullflood/fullflood_gpu/ffgpu_device.h"
#include "../common/gpu/fhcompute_devices.h"

namespace fhk
{

// --- syntax tree --------------------------------------------------------------------------------------------------------

enum class Op
{
    Const, Field, Builtin, Neg, Not, Add, Sub, Mul, Div, Mod, Pow, Lt, Le, Gt, Ge, Eq, Ne, And, Or, Select, Call
};

struct Node
{
    Op op = Op::Const;
    double value = 0.0;
    int field = -1;            // Field: the index of the field
    int dc = 0, dr = 0;        // Field: the neighbour
    std::string name;          // Builtin and Call: the name
    std::vector<std::unique_ptr<Node>> args;
};

struct Statement
{
    int field = -1;
    std::unique_ptr<Node> expr;
};

// a field: an input map (read only, or assigned: then it is also an output) or a new map made by assignment
struct Field
{
    std::string name;
    int input = -1;            // index of the input map, -1 for a new map
    bool assigned = false;
    bool neighbours = false;   // read at a neighbour
};

struct Program
{
    std::vector<Field> fields;
    std::vector<Statement> statements;
    std::map<std::string,double> constants;
    int iterations = 1;
};

inline const std::vector<std::string> & Functions()
{
    static std::vector<std::string> f = {"abs","sqrt","exp","log","log10","sin","cos","tan","asin","acos","atan","atan2","sinh","cosh","tanh",
                                         "floor","ceil","round","sign","min","max","pow","clamp","hypot","if","ismv","fill"};
    return f;
}

inline int FunctionArity(const std::string & f)
{
    if(f == "atan2" || f == "min" || f == "max" || f == "pow" || f == "hypot" || f == "fill") return 2;
    if(f == "clamp" || f == "if") return 3;
    return 1;
}
// the remainder with the sign of b, as Python and the shaders below: a - b * floor(a / b), then corrected so that it
// depends on a and b only and not on how exactly a / b is rounded (GPUs divide with less precision; near a multiple of b
// the floor could then differ by one and the remainder by b; a remainder within rounding of b counts as 0)
static inline float Mod(float a, float b)
{
    if(b == 0.0f) return std::numeric_limits<float>::quiet_NaN();
    float r = a - b * std::floor(a / b);
    if(r != 0.0f && (r < 0.0f) != (b < 0.0f)) r += b;
    if(std::fabs(r) >= std::fabs(b) - (std::fabs(a) + std::fabs(b)) * 1e-6f) r -= b;   // (a remainder of almost b is 0)
    return r;
}


// --- parser -------------------------------------------------------------------------------------------------------------

class Parser
{
    const std::string & s;
    size_t p = 0;
    Program & prog;
    std::string err;

    void Skip()
    {
        while(p < s.size() && (s[p] == ' ' || s[p] == '\t' || s[p] == '\r'))
        {
            p++;
        }
        // comments to the end of the line
        if(p + 1 < s.size() && s[p] == '/' && s[p + 1] == '/')
        {
            while(p < s.size() && s[p] != '\n') p++;
        }
    }
    bool Peek(const char * t)
    {
        Skip();
        size_t n = std::strlen(t);
        return s.compare(p,n,t) == 0;
    }
    bool Accept(const char * t)
    {
        if(Peek(t))
        {
            p += std::strlen(t);
            return true;
        }
        return false;
    }
    bool Fail(const std::string & e)
    {
        if(err.empty())
        {
            err = e + " (at character " + std::to_string(p + 1) + ")";
        }
        return false;
    }
    std::string Name()
    {
        Skip();
        size_t b = p;
        if(p < s.size() && (std::isalpha((unsigned char)(s[p])) || s[p] == '_'))
        {
            while(p < s.size() && (std::isalnum((unsigned char)(s[p])) || s[p] == '_')) p++;
        }
        return s.substr(b,p - b);
    }

public:
    Parser(const std::string & text, Program & pr) : s(text), prog(pr) {}
    const std::string & Error() const { return err; }

    int FieldIndex(const std::string & n, bool create)
    {
        for(size_t i = 0; i < prog.fields.size(); i++)
        {
            if(prog.fields[i].name == n) return (int)(i);
        }
        if(!create) return -1;
        Field f;
        f.name = n;
        prog.fields.push_back(f);
        return (int)(prog.fields.size() - 1);
    }

    std::unique_ptr<Node> Primary()
    {
        Skip();
        auto n = std::make_unique<Node>();
        if(Accept("("))
        {
            n = Expression();
            if(!Accept(")")) Fail("A ) is missing");
            return n;
        }
        if(p < s.size() && (std::isdigit((unsigned char)(s[p])) || s[p] == '.'))
        {
            char * end = nullptr;
            n->op = Op::Const;
            n->value = std::strtod(s.c_str() + p,&end);
            p = (size_t)(end - s.c_str());
            return n;
        }
        std::string nm = Name();
        if(nm.empty())
        {
            Fail("A value is expected");
            return n;
        }
        if(Peek("("))
        {
            Accept("(");
            if(std::find(Functions().begin(),Functions().end(),nm) == Functions().end())
            {
                Fail("Unknown function " + nm);
                return n;
            }
            n->op = Op::Call;
            n->name = nm;
            if(!Peek(")"))
            {
                do
                {
                    n->args.push_back(Expression());
                }while(Accept(","));
            }
            if(!Accept(")")) Fail("A ) is missing after the arguments of " + nm);
            if((int)(n->args.size()) != FunctionArity(nm)) Fail(nm + " takes " + std::to_string(FunctionArity(nm)) + " argument(s)");
            return n;
        }
        if(nm == "x" || nm == "y" || nm == "col" || nm == "row" || nm == "cellsize" || nm == "iter")
        {
            n->op = Op::Builtin;
            n->name = nm;
            return n;
        }
        if(nm == "mv" || nm == "nan")
        {
            n->op = Op::Const;
            n->value = std::numeric_limits<double>::quiet_NaN();
            return n;
        }
        if(nm == "pi")
        {
            n->op = Op::Const;
            n->value = 3.14159265358979323846;
            return n;
        }
        auto ci = prog.constants.find(nm);
        if(ci != prog.constants.end() && FieldIndex(nm,false) < 0)
        {
            n->op = Op::Const;
            n->value = ci->second;
            return n;
        }
        int f = FieldIndex(nm,false);
        if(f < 0)
        {
            Fail("Unknown name " + nm + " (not a map, constant or function)");
            return n;
        }
        n->op = Op::Field;
        n->field = f;
        if(Accept("["))
        {
            auto num = [this]() -> int
            {
                Skip();
                char * end = nullptr;
                long v = std::strtol(s.c_str() + p,&end,10);
                if(end == s.c_str() + p) Fail("A whole number is expected");
                p = (size_t)(end - s.c_str());
                return (int)(v);
            };
            n->dc = num();
            if(!Accept(",")) Fail("Neighbours are written as name[dx,dy]");
            n->dr = num();
            if(!Accept("]")) Fail("A ] is missing");
            if(n->dc != 0 || n->dr != 0) prog.fields[(size_t)(f)].neighbours = true;
        }
        return n;
    }

    std::unique_ptr<Node> Unary()
    {
        if(Accept("-"))
        {
            auto n = std::make_unique<Node>();
            n->op = Op::Neg;
            n->args.push_back(Unary());
            return n;
        }
        if(Accept("+")) return Unary();
        if(Peek("!") && !Peek("!="))
        {
            Accept("!");
            auto n = std::make_unique<Node>();
            n->op = Op::Not;
            n->args.push_back(Unary());
            return n;
        }
        return Power();
    }
    std::unique_ptr<Node> Power()
    {
        auto a = Primary();
        if(Accept("^"))
        {
            auto n = std::make_unique<Node>();
            n->op = Op::Pow;
            n->args.push_back(std::move(a));
            n->args.push_back(Unary());       // right associative
            return n;
        }
        return a;
    }
    std::unique_ptr<Node> Binary(std::unique_ptr<Node> a, Op op, std::unique_ptr<Node> b)
    {
        auto n = std::make_unique<Node>();
        n->op = op;
        n->args.push_back(std::move(a));
        n->args.push_back(std::move(b));
        return n;
    }
    std::unique_ptr<Node> Term()
    {
        auto a = Unary();
        while(true)
        {
            if(Accept("*")) a = Binary(std::move(a),Op::Mul,Unary());
            else if(Peek("/") && !Peek("//")) { Accept("/"); a = Binary(std::move(a),Op::Div,Unary()); }
            else if(Accept("%")) a = Binary(std::move(a),Op::Mod,Unary());
            else return a;
        }
    }
    std::unique_ptr<Node> Sum()
    {
        auto a = Term();
        while(true)
        {
            if(Accept("+")) a = Binary(std::move(a),Op::Add,Term());
            else if(Accept("-")) a = Binary(std::move(a),Op::Sub,Term());
            else return a;
        }
    }
    std::unique_ptr<Node> Compare()
    {
        auto a = Sum();
        while(true)
        {
            if(Accept("<=")) a = Binary(std::move(a),Op::Le,Sum());
            else if(Accept(">=")) a = Binary(std::move(a),Op::Ge,Sum());
            else if(Accept("<")) a = Binary(std::move(a),Op::Lt,Sum());
            else if(Accept(">")) a = Binary(std::move(a),Op::Gt,Sum());
            else return a;
        }
    }
    std::unique_ptr<Node> Equality()
    {
        auto a = Compare();
        while(true)
        {
            if(Accept("==")) a = Binary(std::move(a),Op::Eq,Compare());
            else if(Accept("!=")) a = Binary(std::move(a),Op::Ne,Compare());
            else return a;
        }
    }
    std::unique_ptr<Node> AndExpr()
    {
        auto a = Equality();
        while(Accept("&&")) a = Binary(std::move(a),Op::And,Equality());
        return a;
    }
    std::unique_ptr<Node> OrExpr()
    {
        auto a = AndExpr();
        while(Accept("||")) a = Binary(std::move(a),Op::Or,AndExpr());
        return a;
    }
    std::unique_ptr<Node> Expression()
    {
        auto c = OrExpr();
        if(Accept("?"))
        {
            auto n = std::make_unique<Node>();
            n->op = Op::Select;
            n->args.push_back(std::move(c));
            n->args.push_back(Expression());
            if(!Accept(":")) Fail("A : is missing in c ? a : b");
            n->args.push_back(Expression());
            return n;
        }
        return c;
    }

    bool Parse()
    {
        while(true)
        {
            Skip();
            while(p < s.size() && (s[p] == ';' || s[p] == '\n')) { p++; Skip(); }
            if(p >= s.size()) break;
            std::string nm = Name();
            if(nm.empty() || !Accept("=") || Peek("="))
            {
                return Fail("A statement is name = expression");
            }
            Statement st;
            st.expr = Expression();
            if(!err.empty()) return false;
            st.field = FieldIndex(nm,true);
            prog.fields[(size_t)(st.field)].assigned = true;
            prog.statements.push_back(std::move(st));
            Skip();
            if(p < s.size() && s[p] != ';' && s[p] != '\n') return Fail("Unexpected text");
        }
        if(prog.statements.empty()) return Fail("No statements");
        return err.empty();
    }
};

// --- CPU: the expression evaluated on a row of cells at a time ------------------------------------------------------

constexpr int SEG = 256;

struct Grid
{
    int rows = 0, cols = 0;
    double west = 0, north = 0, dx = 1, dy = -1;
};

struct CpuState
{
    const Program * prog = nullptr;
    Grid g;
    std::vector<const float *> read;    // per field: the values to read (previous iteration)
    std::vector<float *> write;         // per assigned field: where the new values go
    int iter = 0;
};

inline float NaNf() { return std::numeric_limits<float>::quiet_NaN(); }

// evaluates a node for the cells r, c0..c0+n-1 into out; cur: the current values of the fields in this segment
inline void Eval(const Node & nd, const CpuState & st, int r, int c0, int n, std::vector<std::vector<float>> & cur, std::vector<char> & has_cur, float * out)
{
    switch(nd.op)
    {
        case Op::Const:
            for(int i = 0; i < n; i++) out[i] = (float)(nd.value);
            return;
        case Op::Field:
        {
            if(nd.dc == 0 && nd.dr == 0 && has_cur[(size_t)(nd.field)])
            {
                std::copy(cur[(size_t)(nd.field)].begin(),cur[(size_t)(nd.field)].begin() + n,out);
                return;
            }
            const float * src = st.read[(size_t)(nd.field)];
            int rr = std::clamp(r + nd.dr,0,st.g.rows - 1);
            const float * row = src + (size_t)(rr) * (size_t)(st.g.cols);
            for(int i = 0; i < n; i++)
            {
                out[i] = row[std::clamp(c0 + i + nd.dc,0,st.g.cols - 1)];
            }
            return;
        }
        case Op::Builtin:
            for(int i = 0; i < n; i++)
            {
                const std::string & b = nd.name;
                double v = 0.0;
                if(b == "x") v = st.g.west + (c0 + i + 0.5) * st.g.dx;
                else if(b == "y") v = st.g.north + (r + 0.5) * st.g.dy;
                else if(b == "col") v = c0 + i;
                else if(b == "row") v = r;
                else if(b == "cellsize") v = std::fabs(st.g.dx);
                else if(b == "iter") v = st.iter;
                out[i] = (float)(v);
            }
            return;
        default: break;
    }
    // the arguments into temporary rows
    std::vector<float> a[3];
    for(size_t k = 0; k < nd.args.size() && k < 3; k++)
    {
        a[k].resize((size_t)(n));
        Eval(*nd.args[k],st,r,c0,n,cur,has_cur,a[k].data());
    }
    const float * x = a[0].data();
    const float * y = nd.args.size() > 1? a[1].data() : nullptr;
    const float * z = nd.args.size() > 2? a[2].data() : nullptr;
    auto b2f = [](bool v){ return v? 1.0f : 0.0f; };
    switch(nd.op)
    {
        case Op::Neg: for(int i = 0; i < n; i++) out[i] = -x[i]; break;
        case Op::Not: for(int i = 0; i < n; i++) out[i] = std::isnan(x[i])? NaNf() : b2f(x[i] == 0.0f); break;
        case Op::Add: for(int i = 0; i < n; i++) out[i] = x[i] + y[i]; break;
        case Op::Sub: for(int i = 0; i < n; i++) out[i] = x[i] - y[i]; break;
        case Op::Mul: for(int i = 0; i < n; i++) out[i] = x[i] * y[i]; break;
        case Op::Div: for(int i = 0; i < n; i++) out[i] = y[i] == 0.0f? NaNf() : x[i] / y[i]; break;
        case Op::Mod: for(int i = 0; i < n; i++) out[i] = Mod(x[i], y[i]); break;
        case Op::Pow: for(int i = 0; i < n; i++) out[i] = std::pow(x[i],y[i]); break;
        case Op::Lt: for(int i = 0; i < n; i++) out[i] = std::isnan(x[i]) || std::isnan(y[i])? NaNf() : b2f(x[i] < y[i]); break;
        case Op::Le: for(int i = 0; i < n; i++) out[i] = std::isnan(x[i]) || std::isnan(y[i])? NaNf() : b2f(x[i] <= y[i]); break;
        case Op::Gt: for(int i = 0; i < n; i++) out[i] = std::isnan(x[i]) || std::isnan(y[i])? NaNf() : b2f(x[i] > y[i]); break;
        case Op::Ge: for(int i = 0; i < n; i++) out[i] = std::isnan(x[i]) || std::isnan(y[i])? NaNf() : b2f(x[i] >= y[i]); break;
        case Op::Eq: for(int i = 0; i < n; i++) out[i] = std::isnan(x[i]) || std::isnan(y[i])? NaNf() : b2f(x[i] == y[i]); break;
        case Op::Ne: for(int i = 0; i < n; i++) out[i] = std::isnan(x[i]) || std::isnan(y[i])? NaNf() : b2f(x[i] != y[i]); break;
        case Op::And: for(int i = 0; i < n; i++) out[i] = std::isnan(x[i]) || std::isnan(y[i])? NaNf() : b2f(x[i] != 0.0f && y[i] != 0.0f); break;
        case Op::Or: for(int i = 0; i < n; i++) out[i] = std::isnan(x[i]) || std::isnan(y[i])? NaNf() : b2f(x[i] != 0.0f || y[i] != 0.0f); break;
        case Op::Select: for(int i = 0; i < n; i++) out[i] = std::isnan(x[i])? NaNf() : (x[i] != 0.0f? y[i] : z[i]); break;
        case Op::Call:
        {
            const std::string & f = nd.name;
            for(int i = 0; i < n; i++)
            {
                float v = x[i];
                float r2 = y? y[i] : 0.0f;
                float o = 0.0f;
                if(f == "abs") o = std::fabs(v);
                else if(f == "sqrt") o = v < 0.0f? NaNf() : std::sqrt(v);
                else if(f == "exp") o = std::exp(v);
                else if(f == "log") o = v <= 0.0f? NaNf() : std::log(v);
                else if(f == "log10") o = v <= 0.0f? NaNf() : std::log10(v);
                else if(f == "sin") o = std::sin(v);
                else if(f == "cos") o = std::cos(v);
                else if(f == "tan") o = std::tan(v);
                else if(f == "asin") o = std::asin(std::clamp(v,-1.0f,1.0f));
                else if(f == "acos") o = std::acos(std::clamp(v,-1.0f,1.0f));
                else if(f == "atan") o = std::atan(v);
                else if(f == "atan2") o = std::atan2(v,r2);
                else if(f == "sinh") o = std::sinh(v);
                else if(f == "cosh") o = std::cosh(v);
                else if(f == "tanh") o = std::tanh(v);
                else if(f == "floor") o = std::floor(v);
                else if(f == "ceil") o = std::ceil(v);
                else if(f == "round") o = std::round(v);
                else if(f == "sign") o = (float)((v > 0.0f) - (v < 0.0f));
                else if(f == "min") o = std::isnan(v) || std::isnan(r2)? NaNf() : std::min(v,r2);
                else if(f == "max") o = std::isnan(v) || std::isnan(r2)? NaNf() : std::max(v,r2);
                else if(f == "pow") o = std::pow(v,r2);
                else if(f == "hypot") o = std::hypot(v,r2);
                else if(f == "clamp") o = std::isnan(v)? NaNf() : std::min(std::max(v,r2),z[i]);
                else if(f == "if") o = std::isnan(v)? NaNf() : (v != 0.0f? r2 : z[i]);
                else if(f == "ismv") o = std::isnan(v)? 1.0f : 0.0f;
                else if(f == "fill") o = std::isnan(v)? r2 : v;
                out[i] = o;
            }
            break;
        }
        default: break;
    }
}

// one iteration of the program on the rows r0..r1 (exclusive)
inline void RunRows(const CpuState & st, int r0, int r1)
{
    const Program & pr = *st.prog;
    std::vector<std::vector<float>> cur(pr.fields.size(),std::vector<float>(SEG));
    std::vector<char> has(pr.fields.size(),0);
    std::vector<float> tmp(SEG);
    for(int r = r0; r < r1; r++)
    {
        for(int c0 = 0; c0 < st.g.cols; c0 += SEG)
        {
            int n = std::min(SEG,st.g.cols - c0);
            std::fill(has.begin(),has.end(),0);
            for(const Statement & s : pr.statements)
            {
                Eval(*s.expr,st,r,c0,n,cur,has,tmp.data());
                std::copy(tmp.begin(),tmp.begin() + n,cur[(size_t)(s.field)].begin());
                has[(size_t)(s.field)] = 1;
            }
            for(size_t f = 0; f < pr.fields.size(); f++)
            {
                if(pr.fields[f].assigned && st.write[f] != nullptr)
                {
                    std::copy(cur[f].begin(),cur[f].begin() + n,st.write[f] + (size_t)(r) * (size_t)(st.g.cols) + c0);
                }
            }
        }
    }
}

// --- GPU: the program as a compute shader ------------------------------------------------------------------------------

inline std::string GlslNumber(double v)
{
    if(std::isnan(v)) return "uintBitsToFloat(0x7fc00000u)";
    if(std::isinf(v)) return v > 0? "uintBitsToFloat(0x7f800000u)" : "uintBitsToFloat(0xff800000u)";
    std::ostringstream o;
    o.precision(9);
    o << std::scientific << v;
    return o.str();
}

inline std::string Glsl(const Node & nd)
{
    auto A = [&nd](size_t k){ return "(" + Glsl(*nd.args[k]) + ")"; };
    switch(nd.op)
    {
        case Op::Const: return GlslNumber(nd.value);
        case Op::Field:
            if(nd.dc == 0 && nd.dr == 0) return "v" + std::to_string(nd.field);
            return "rd" + std::to_string(nd.field) + "(r + (" + std::to_string(nd.dr) + "), c + (" + std::to_string(nd.dc) + "))";
        case Op::Builtin:
            if(nd.name == "x") return "(u_west + (float(c) + 0.5) * u_dx)";
            if(nd.name == "y") return "(u_north + (float(r) + 0.5) * u_dy)";
            if(nd.name == "col") return "float(c)";
            if(nd.name == "row") return "float(r)";
            if(nd.name == "cellsize") return "abs(u_dx)";
            return "float(u_iter)";
        case Op::Neg: return "(-" + A(0) + ")";
        case Op::Not: return "fnot" + A(0);
        case Op::Add: return "(" + A(0) + " + " + A(1) + ")";
        case Op::Sub: return "(" + A(0) + " - " + A(1) + ")";
        case Op::Mul: return "(" + A(0) + " * " + A(1) + ")";
        case Op::Div: return "fdiv(" + A(0) + ", " + A(1) + ")";
        case Op::Mod: return "fmod2(" + A(0) + ", " + A(1) + ")";
        case Op::Pow: return "pow(" + A(0) + ", " + A(1) + ")";
        case Op::Lt: return "fcmp(" + A(0) + ", " + A(1) + ", 0)";
        case Op::Le: return "fcmp(" + A(0) + ", " + A(1) + ", 1)";
        case Op::Gt: return "fcmp(" + A(0) + ", " + A(1) + ", 2)";
        case Op::Ge: return "fcmp(" + A(0) + ", " + A(1) + ", 3)";
        case Op::Eq: return "fcmp(" + A(0) + ", " + A(1) + ", 4)";
        case Op::Ne: return "fcmp(" + A(0) + ", " + A(1) + ", 5)";
        case Op::And: return "fcmp(" + A(0) + ", " + A(1) + ", 6)";
        case Op::Or: return "fcmp(" + A(0) + ", " + A(1) + ", 7)";
        case Op::Select: return "fsel(" + A(0) + ", " + A(1) + ", " + A(2) + ")";
        case Op::Call:
        {
            const std::string & f = nd.name;
            if(f == "log10") return "(log(" + A(0) + ") / 2.302585093)";
            if(f == "atan2") return "fatan2(" + A(0) + ", " + A(1) + ")";
            if(f == "round") return "fround(" + A(0) + ")";
            if(f == "hypot") return "length(vec2(" + A(0) + ", " + A(1) + "))";
            if(f == "if") return "fsel(" + A(0) + ", " + A(1) + ", " + A(2) + ")";
            if(f == "ismv") return "(isnan(" + A(0) + ") ? 1.0 : 0.0)";
            if(f == "fill") return "ffill(" + A(0) + ", " + A(1) + ")";
            if(f == "min" || f == "max") return "f" + f + "(" + A(0) + ", " + A(1) + ")";
            if(f == "asin" || f == "acos") return f + "(clamp(" + A(0) + ", -1.0, 1.0))";
            std::string s = f + "(";
            for(size_t k = 0; k < nd.args.size(); k++) s += (k? ", " : "") + A(k);
            return s + ")";
        }
    }
    return "0.0";
}

inline std::string Shader(const Program & pr)
{
    std::ostringstream o;
    o << "#version 430\nlayout(local_size_x = 16, local_size_y = 16) in;\n";
    o << "uniform int u_rows; uniform int u_cols; uniform int u_iter; uniform float u_west; uniform float u_north; uniform float u_dx; uniform float u_dy;\n";
    // a buffer to read per field, and one to write per assigned field
    int b = 0;
    std::vector<int> wb(pr.fields.size(),-1);
    for(size_t f = 0; f < pr.fields.size(); f++)
    {
        o << "layout(std430, binding = " << b << ") readonly buffer R" << f << " { float r" << f << "[]; };\n";
        b++;
    }
    for(size_t f = 0; f < pr.fields.size(); f++)
    {
        if(!pr.fields[f].assigned) continue;
        o << "layout(std430, binding = " << b << ") writeonly buffer W" << f << " { float w" << f << "[]; };\n";
        wb[f] = b++;
    }
    o << "const float NAN = uintBitsToFloat(0x7fc00000u);\n";
    o << "float fnot(float a) { return isnan(a) ? NAN : (a == 0.0 ? 1.0 : 0.0); }\n";
    o << "float fdiv(float a, float b) { return b == 0.0 ? NAN : a / b; }\n";
    o << "float fmod2(float a, float b) { if(b == 0.0) return NAN; float r = a - b * floor(a / b); if(r != 0.0 && (r < 0.0) != (b < 0.0)) r += b; if(abs(r) >= abs(b) - (abs(a) + abs(b)) * 1e-6) r -= b; return r; }\n";
    o << "float fsel(float c, float a, float b) { return isnan(c) ? NAN : (c != 0.0 ? a : b); }\n";
    o << "float ffill(float a, float b) { return isnan(a) ? b : a; }\n";
    // as the CPU, std::atan2 and std::round: 0 for atan2(0,0), which shaders leave undefined; halves away from zero
    o << "float fatan2(float y, float x) { return (x == 0.0 && y == 0.0) ? 0.0 : atan(y, x); }\n";
    o << "float fround(float a) { return sign(a) * floor(abs(a) + 0.5); }\n";
    o << "float fmin(float a, float b) { return (isnan(a) || isnan(b)) ? NAN : min(a, b); }\n";
    o << "float fmax(float a, float b) { return (isnan(a) || isnan(b)) ? NAN : max(a, b); }\n";
    o << "float fcmp(float a, float b, int k) { if(isnan(a) || isnan(b)) return NAN; bool v = false;\n"
         " if(k == 0) v = a < b; else if(k == 1) v = a <= b; else if(k == 2) v = a > b; else if(k == 3) v = a >= b;\n"
         " else if(k == 4) v = a == b; else if(k == 5) v = a != b; else if(k == 6) v = a != 0.0 && b != 0.0; else v = a != 0.0 || b != 0.0;\n"
         " return v ? 1.0 : 0.0; }\n";
    for(size_t f = 0; f < pr.fields.size(); f++)
    {
        o << "float rd" << f << "(int r, int c) { r = clamp(r, 0, u_rows - 1); c = clamp(c, 0, u_cols - 1); return r" << f << "[r * u_cols + c]; }\n";
    }
    o << "void main() {\n int c = int(gl_GlobalInvocationID.x); int r = int(gl_GlobalInvocationID.y);\n";
    o << " if(c >= u_cols || r >= u_rows) return;\n int i = r * u_cols + c;\n";
    for(size_t f = 0; f < pr.fields.size(); f++)
    {
        o << " float v" << f << " = r" << f << "[i];\n";
    }
    for(const Statement & s : pr.statements)
    {
        o << " v" << s.field << " = " << Glsl(*s.expr) << ";\n";
    }
    for(size_t f = 0; f < pr.fields.size(); f++)
    {
        if(pr.fields[f].assigned) o << " w" << f << "[i] = v" << f << ";\n";
    }
    o << "}\n";
    return o.str();
}

// --- the same program in WGSL (WebGPU): the functions of the GLSL above, the parameters in struct Params ---------------

inline std::string WgslNumber(double v)
{
    if(std::isnan(v)) return "bitcast<f32>(0x7fc00000u)";
    if(std::isinf(v)) return v > 0? "bitcast<f32>(0x7f800000u)" : "bitcast<f32>(0xff800000u)";
    std::ostringstream o;
    o.precision(9);
    o << std::scientific << v;
    return o.str();
}

inline std::string Wgsl(const Node & nd)
{
    auto A = [&nd](size_t k){ return "(" + Wgsl(*nd.args[k]) + ")"; };
    switch(nd.op)
    {
        case Op::Const: return WgslNumber(nd.value);
        case Op::Field:
            if(nd.dc == 0 && nd.dr == 0) return "v" + std::to_string(nd.field);
            return "rd" + std::to_string(nd.field) + "(r + (" + std::to_string(nd.dr) + "), c + (" + std::to_string(nd.dc) + "))";
        case Op::Builtin:
            if(nd.name == "x") return "(P.u_west + (f32(c) + 0.5) * P.u_dx)";
            if(nd.name == "y") return "(P.u_north + (f32(r) + 0.5) * P.u_dy)";
            if(nd.name == "col") return "f32(c)";
            if(nd.name == "row") return "f32(r)";
            if(nd.name == "cellsize") return "abs(P.u_dx)";
            return "f32(P.u_iter)";
        case Op::Neg: return "(-" + A(0) + ")";
        case Op::Not: return "fnot" + A(0);
        case Op::Add: return "(" + A(0) + " + " + A(1) + ")";
        case Op::Sub: return "(" + A(0) + " - " + A(1) + ")";
        case Op::Mul: return "(" + A(0) + " * " + A(1) + ")";
        case Op::Div: return "fdiv(" + A(0) + ", " + A(1) + ")";
        case Op::Mod: return "fmod2(" + A(0) + ", " + A(1) + ")";
        case Op::Pow: return "pow(" + A(0) + ", " + A(1) + ")";
        case Op::Lt: return "fcmp(" + A(0) + ", " + A(1) + ", 0)";
        case Op::Le: return "fcmp(" + A(0) + ", " + A(1) + ", 1)";
        case Op::Gt: return "fcmp(" + A(0) + ", " + A(1) + ", 2)";
        case Op::Ge: return "fcmp(" + A(0) + ", " + A(1) + ", 3)";
        case Op::Eq: return "fcmp(" + A(0) + ", " + A(1) + ", 4)";
        case Op::Ne: return "fcmp(" + A(0) + ", " + A(1) + ", 5)";
        case Op::And: return "fcmp(" + A(0) + ", " + A(1) + ", 6)";
        case Op::Or: return "fcmp(" + A(0) + ", " + A(1) + ", 7)";
        case Op::Select: return "fsel(" + A(0) + ", " + A(1) + ", " + A(2) + ")";
        case Op::Call:
        {
            const std::string & f = nd.name;
            if(f == "log10") return "(log(" + A(0) + ") / 2.302585093)";
            if(f == "atan2") return "fatan2(" + A(0) + ", " + A(1) + ")";
            if(f == "round") return "fround(" + A(0) + ")";
            if(f == "hypot") return "length(vec2<f32>(" + A(0) + ", " + A(1) + "))";
            if(f == "if") return "fsel(" + A(0) + ", " + A(1) + ", " + A(2) + ")";
            if(f == "ismv") return "select(0.0, 1.0, fisnan" + A(0) + ")";
            if(f == "fill") return "ffill(" + A(0) + ", " + A(1) + ")";
            if(f == "min" || f == "max") return "f" + f + "(" + A(0) + ", " + A(1) + ")";
            if(f == "asin" || f == "acos") return f + "(clamp(" + A(0) + ", -1.0, 1.0))";
            std::string s = f + "(";
            for(size_t k = 0; k < nd.args.size(); k++) s += (k? ", " : "") + A(k);
            return s + ")";
        }
    }
    return "0.0";
}

inline std::string ShaderWgsl(const Program & pr)
{
    std::ostringstream o;
    o << "struct Params { u_rows: i32, u_cols: i32, u_iter: i32, u_west: f32, u_north: f32, u_dx: f32, u_dy: f32 };\n";
    int b = 0;
    for(size_t f = 0; f < pr.fields.size(); f++)
    {
        o << "@group(0) @binding(" << b++ << ") var<storage, read> r" << f << ": array<f32>;\n";
    }
    for(size_t f = 0; f < pr.fields.size(); f++)
    {
        if(pr.fields[f].assigned) o << "@group(0) @binding(" << b++ << ") var<storage, read_write> w" << f << ": array<f32>;\n";
    }
    o << "@group(0) @binding(" << b << ") var<uniform> P: Params;\n";
    o << "fn fisnan(a: f32) -> bool { return (bitcast<u32>(a) & 0x7fffffffu) > 0x7f800000u; }\n";
    o << "const NAN_BITS: u32 = 0x7fc00000u;\n";
    o << "fn fnan() -> f32 { return bitcast<f32>(NAN_BITS); }\n";
    o << "fn fnot(a: f32) -> f32 { if(fisnan(a)) { return fnan(); } return select(0.0, 1.0, a == 0.0); }\n";
    o << "fn fdiv(a: f32, b: f32) -> f32 { if(b == 0.0) { return fnan(); } return a / b; }\n";
    o << "fn fmod2(a: f32, b: f32) -> f32 { if(b == 0.0) { return fnan(); } var r = a - b * floor(a / b); if(r != 0.0 && (r < 0.0) != (b < 0.0)) { r += b; } if(abs(r) >= abs(b) - (abs(a) + abs(b)) * 1e-6) { r -= b; } return r; }\n";
    o << "fn fsel(c: f32, a: f32, b: f32) -> f32 { if(fisnan(c)) { return fnan(); } return select(b, a, c != 0.0); }\n";
    o << "fn ffill(a: f32, b: f32) -> f32 { return select(a, b, fisnan(a)); }\n";
    o << "fn fatan2(y: f32, x: f32) -> f32 { if(x == 0.0 && y == 0.0) { return 0.0; } return atan2(y, x); }\n";
    o << "fn fround(a: f32) -> f32 { return sign(a) * floor(abs(a) + 0.5); }\n";
    o << "fn fmin(a: f32, b: f32) -> f32 { if(fisnan(a) || fisnan(b)) { return fnan(); } return min(a, b); }\n";
    o << "fn fmax(a: f32, b: f32) -> f32 { if(fisnan(a) || fisnan(b)) { return fnan(); } return max(a, b); }\n";
    o << "fn fcmp(a: f32, b: f32, k: i32) -> f32 { if(fisnan(a) || fisnan(b)) { return fnan(); } var v = false;\n"
         " if(k == 0) { v = a < b; } else if(k == 1) { v = a <= b; } else if(k == 2) { v = a > b; } else if(k == 3) { v = a >= b; }\n"
         " else if(k == 4) { v = a == b; } else if(k == 5) { v = a != b; } else if(k == 6) { v = a != 0.0 && b != 0.0; } else { v = a != 0.0 || b != 0.0; }\n"
         " return select(0.0, 1.0, v); }\n";
    for(size_t f = 0; f < pr.fields.size(); f++)
    {
        o << "fn rd" << f << "(r: i32, c: i32) -> f32 { let rr = clamp(r, 0, P.u_rows - 1); let cc = clamp(c, 0, P.u_cols - 1); return r" << f << "[rr * P.u_cols + cc]; }\n";
    }
    o << "@compute @workgroup_size(16, 16) fn main(@builtin(global_invocation_id) id: vec3<u32>) {\n";
    o << " let c = i32(id.x); let r = i32(id.y);\n if(c >= P.u_cols || r >= P.u_rows) { return; }\n let i = r * P.u_cols + c;\n";
    for(size_t f = 0; f < pr.fields.size(); f++)
    {
        o << " var v" << f << ": f32 = r" << f << "[i];\n";
    }
    for(const Statement & s : pr.statements)
    {
        o << " v" << s.field << " = " << Wgsl(*s.expr) << ";\n";
    }
    for(size_t f = 0; f < pr.fields.size(); f++)
    {
        if(pr.fields[f].assigned) o << " w" << f << "[i] = v" << f << ";\n";
    }
    o << "}\n";
    return o.str();
}

// the parameters of the kernels, in the order of struct Params of the WGSL
inline std::vector<fhcompute::Param> KernelParams()
{
    using T = fhcompute::Param::Type;
    return {{"u_rows",T::Int},{"u_cols",T::Int},{"u_iter",T::Int},{"u_west",T::Float},{"u_north",T::Float},{"u_dx",T::Float},{"u_dy",T::Float}};
}

#if FF_HAS_FULLFLOOD_GPU || FH_HAS_WEBGPU
// the GPU of the kernels (made once; OpenGL: its context made current while a kernel runs). fhcompute.h
struct GpuKernelContext
{
    std::mutex mutex;
    std::unique_ptr<fhcompute::Device> dev;
    bool tried = false;
    bool ok = false;
    std::string error;
    int max_blocks = 8;
    long long max_bytes = 0;
};

inline GpuKernelContext & GpuContext()
{
    static GpuKernelContext c;
    return c;
}

// makes the device once (with the lock of gc held): OpenGL 4.3, else WebGPU (fhcompute_devices.h)
inline void InitGpu(GpuKernelContext & gc)
{
    if(gc.tried) return;
    gc.tried = true;
    gc.dev = fhcompute::MakeDevice(fhcompute::Api::Auto,gc.error);
    gc.ok = gc.dev != nullptr;
    if(gc.ok)
    {
        gc.max_blocks = gc.dev->GetInfo().max_buffers;
        gc.max_bytes = (long long)(gc.dev->GetInfo().max_buffer_bytes);
    }
}

// runs the program on the GPU; values: per field the values (in: the start, out: the result); false with err when the
// GPU can not do it
inline bool RunGpu(const Program & pr, const Grid & g, std::vector<std::vector<float>> & values, std::string & err)
{
    GpuKernelContext & gc = GpuContext();
    std::lock_guard<std::mutex> lock(gc.mutex);
    InitGpu(gc);
    if(!gc.ok)
    {
        err = gc.error.empty()? std::string("No GPU") : gc.error;
        return false;
    }
    int nblocks = 0;
    for(const Field & f : pr.fields) nblocks += f.assigned? 2 : 1;
    if(nblocks > gc.max_blocks)
    {
        err = "The kernel uses " + std::to_string(nblocks) + " buffers, the GPU has " + std::to_string(gc.max_blocks);
        return false;
    }
    size_t cells = (size_t)(g.rows) * (size_t)(g.cols);
    if(gc.max_bytes > 0 && (long long)(cells * sizeof(float)) > gc.max_bytes)
    {
        err = "The maps are larger than a GPU buffer";
        return false;
    }
    fhcompute::Device & d = *gc.dev;
    d.Begin();
    bool ok = true;
    fhcompute::KernelSource src;
    src.label = "the kernel";
    src.glsl = Shader(pr);
    src.wgsl = d.GetApi() == fhcompute::Api::WebGPU? ShaderWgsl(pr) : std::string();
    src.params = KernelParams();
    fhcompute::Kernel k = d.CreateKernel(src,err);
    if(k == 0)
    {
        d.End();
        return false;
    }
    // per field a buffer to read; per assigned field a second one, swapped every iteration
    std::vector<fhcompute::Buffer> rbuf(pr.fields.size(),0), wbuf(pr.fields.size(),0);
    for(size_t f = 0; f < pr.fields.size(); f++)
    {
        rbuf[f] = d.CreateBuffer(cells * sizeof(float),values[f].data());
        if(pr.fields[f].assigned) wbuf[f] = d.CreateBuffer(cells * sizeof(float),nullptr);
    }
    std::string gerr;
    if(d.TakeError(gerr))
    {
        err = "The GPU has not enough memory for the maps";
        ok = false;
    }
    d.SetInt(k,"u_rows",g.rows);
    d.SetInt(k,"u_cols",g.cols);
    d.SetFloat(k,"u_west",(float)(g.west));
    d.SetFloat(k,"u_north",(float)(g.north));
    d.SetFloat(k,"u_dx",(float)(g.dx));
    d.SetFloat(k,"u_dy",(float)(g.dy));
    for(int it = 0; ok && it < pr.iterations; it++)
    {
        int b = 0;
        for(size_t f = 0; f < pr.fields.size(); f++) d.Bind(b++,rbuf[f]);
        for(size_t f = 0; f < pr.fields.size(); f++) if(pr.fields[f].assigned) d.Bind(b++,wbuf[f]);
        d.SetInt(k,"u_iter",it);
        d.Dispatch(k,(uint32_t)((g.cols + 15) / 16),(uint32_t)((g.rows + 15) / 16),1);
        d.Barrier();
        for(size_t f = 0; f < pr.fields.size(); f++) if(pr.fields[f].assigned) std::swap(rbuf[f],wbuf[f]);
        if(it % 64 == 63) d.Finish();
    }
    if(ok)
    {
        for(size_t f = 0; f < pr.fields.size(); f++)
        {
            if(!pr.fields[f].assigned) continue;
            d.Read(rbuf[f],0,cells * sizeof(float),values[f].data());
        }
        if(d.TakeError(gerr))
        {
            err = "The GPU failed to run the kernel";
            ok = false;
        }
    }
    for(size_t f = 0; f < pr.fields.size(); f++)
    {
        d.DestroyBuffer(rbuf[f]);
        if(wbuf[f]) d.DestroyBuffer(wbuf[f]);
    }
    d.DestroyKernel(k);
    d.End();
    return ok;
}

// jump flooding on the GPU (see fhdistance.h): every pass one dispatch, the nearest targets in two buffers
inline bool JumpFloodGpu(const std::vector<int> & in, int R, int C, double dx, double dy, const std::vector<int> & steps,
                         std::vector<int> & out, std::string & err)
{
    GpuKernelContext & gc = GpuContext();
    std::lock_guard<std::mutex> lock(gc.mutex);
    InitGpu(gc);
    if(!gc.ok)
    {
        err = gc.error.empty()? std::string("No GPU") : gc.error;
        return false;
    }
    size_t cells = (size_t)(R) * (size_t)(C);
    if(gc.max_bytes > 0 && (long long)(cells * sizeof(int)) > gc.max_bytes)
    {
        err = "The map is larger than a GPU buffer";
        return false;
    }
    static const char * src =
        "#version 430\n"
        "layout(local_size_x = 16, local_size_y = 16) in;\n"
        "layout(std430, binding = 0) readonly buffer A { int a[]; };\n"
        "layout(std430, binding = 1) writeonly buffer B { int b[]; };\n"
        "uniform int u_rows; uniform int u_cols; uniform int u_step; uniform float u_dx; uniform float u_dy;\n"
        "float d2(int r, int c, int s) { float y = float(r - s / u_cols) * u_dy; float x = float(c - s % u_cols) * u_dx; return x * x + y * y; }\n"
        "void main() {\n"
        " int c = int(gl_GlobalInvocationID.x); int r = int(gl_GlobalInvocationID.y);\n"
        " if(c >= u_cols || r >= u_rows) return;\n"
        " int i = r * u_cols + c; int best = a[i]; float bd = best >= 0? d2(r, c, best) : 3.0e38;\n"
        " for(int y = -1; y <= 1; y++) for(int x = -1; x <= 1; x++) {\n"
        "  if(x == 0 && y == 0) continue;\n"
        "  int rr = r + y * u_step; int cc = c + x * u_step;\n"
        "  if(rr < 0 || cc < 0 || rr >= u_rows || cc >= u_cols) continue;\n"
        "  int s = a[rr * u_cols + cc]; if(s < 0) continue;\n"
        "  float d = d2(r, c, s); if(d < bd) { bd = d; best = s; }\n"
        " }\n"
        " b[i] = best;\n"
        "}\n";
    static const char * wgsl =
        "struct Params { u_rows: i32, u_cols: i32, u_step: i32, u_dx: f32, u_dy: f32 };\n"
        "@group(0) @binding(0) var<storage, read> a: array<i32>;\n"
        "@group(0) @binding(1) var<storage, read_write> b: array<i32>;\n"
        "@group(0) @binding(2) var<uniform> P: Params;\n"
        "fn d2(r: i32, c: i32, s: i32) -> f32 { let y = f32(r - s / P.u_cols) * P.u_dy; let x = f32(c - s % P.u_cols) * P.u_dx; return x * x + y * y; }\n"
        "@compute @workgroup_size(16, 16) fn main(@builtin(global_invocation_id) id: vec3<u32>) {\n"
        " let c = i32(id.x); let r = i32(id.y);\n"
        " if(c >= P.u_cols || r >= P.u_rows) { return; }\n"
        " let i = r * P.u_cols + c; var best = a[i]; var bd: f32 = 3.0e38; if(best >= 0) { bd = d2(r, c, best); }\n"
        " for(var y = -1; y <= 1; y++) { for(var x = -1; x <= 1; x++) {\n"
        "  if(x == 0 && y == 0) { continue; }\n"
        "  let rr = r + y * P.u_step; let cc = c + x * P.u_step;\n"
        "  if(rr < 0 || cc < 0 || rr >= P.u_rows || cc >= P.u_cols) { continue; }\n"
        "  let s = a[rr * P.u_cols + cc]; if(s < 0) { continue; }\n"
        "  let d = d2(r, c, s); if(d < bd) { bd = d; best = s; }\n"
        " } }\n"
        " b[i] = best;\n"
        "}\n";
    fhcompute::Device & d = *gc.dev;
    d.Begin();
    fhcompute::KernelSource ks;
    ks.label = "jump flooding";
    ks.glsl = src;
    ks.wgsl = d.GetApi() == fhcompute::Api::WebGPU? std::string(wgsl) : std::string();
    using T = fhcompute::Param::Type;
    ks.params = {{"u_rows",T::Int},{"u_cols",T::Int},{"u_step",T::Int},{"u_dx",T::Float},{"u_dy",T::Float}};
    fhcompute::Kernel k = d.CreateKernel(ks,err);
    if(k == 0)
    {
        d.End();
        return false;
    }
    fhcompute::Buffer buf[2] = {d.CreateBuffer(cells * sizeof(int),in.data()),d.CreateBuffer(cells * sizeof(int),nullptr)};
    std::string gerr;
    bool ok = !d.TakeError(gerr);
    if(!ok) err = "The GPU has not enough memory for the map";
    d.SetInt(k,"u_rows",R);
    d.SetInt(k,"u_cols",C);
    d.SetFloat(k,"u_dx",(float)(dx));
    d.SetFloat(k,"u_dy",(float)(dy));
    for(size_t p = 0; ok && p < steps.size(); p++)
    {
        d.Bind(0,buf[0]);
        d.Bind(1,buf[1]);
        d.SetInt(k,"u_step",steps[p]);
        d.Dispatch(k,(uint32_t)((C + 15) / 16),(uint32_t)((R + 15) / 16),1);
        d.Barrier();
        std::swap(buf[0],buf[1]);
    }
    if(ok)
    {
        out.assign(cells,-1);
        d.Read(buf[0],0,cells * sizeof(int),out.data());
        if(d.TakeError(gerr))
        {
            err = "The GPU failed to run jump flooding";
            ok = false;
        }
    }
    d.DestroyBuffer(buf[0]);
    d.DestroyBuffer(buf[1]);
    d.DestroyKernel(k);
    d.End();
    return ok;
}
#else
// (this build has no GPU code: kernels run on the CPU)
struct GpuKernelContext
{
    bool tried = true;
    bool ok = false;
    std::string error = "this build has no GPU support";
};

inline GpuKernelContext & GpuContext()
{
    static GpuKernelContext c;
    return c;
}

inline bool RunGpu(const Program &, const Grid &, std::vector<std::vector<float>> &, std::string & err)
{
    err = GpuContext().error;
    return false;
}

inline bool JumpFloodGpu(const std::vector<int> &, int, int, double, double, const std::vector<int> &, std::vector<int> &, std::string & err)
{
    err = GpuContext().error;
    return false;
}
#endif

inline void RunCpu(const Program & pr, const Grid & g, std::vector<std::vector<float>> & values, const std::function<bool()> & cancelled)
{
    std::vector<std::vector<float>> next(pr.fields.size());
    for(size_t f = 0; f < pr.fields.size(); f++)
    {
        if(pr.fields[f].assigned) next[f].resize(values[f].size());
    }
    int nt = std::max(1,(int)(std::thread::hardware_concurrency()));
    for(int it = 0; it < pr.iterations; it++)
    {
        CpuState st;
        st.prog = &pr;
        st.g = g;
        st.iter = it;
        for(size_t f = 0; f < pr.fields.size(); f++)
        {
            st.read.push_back(values[f].data());
            st.write.push_back(pr.fields[f].assigned? next[f].data() : nullptr);
        }
        std::atomic<int> nextrow{0};
        std::vector<std::thread> th;
        for(int t = 0; t < nt; t++)
        {
            th.emplace_back([&st,&nextrow,&g]()
            {
                while(true)
                {
                    int r0 = nextrow.fetch_add(16);
                    if(r0 >= g.rows) break;
                    RunRows(st,r0,std::min(g.rows,r0 + 16));
                }
            });
        }
        for(std::thread & t : th) t.join();
        for(size_t f = 0; f < pr.fields.size(); f++)
        {
            if(pr.fields[f].assigned) values[f].swap(next[f]);
        }
        if(cancelled && cancelled()) break;
    }
}

} // namespace fhk

// runs a kernel; maps and names: the input maps; options: iterations=, gpu=auto|on|off, other name=value constants
FHKernelResult FHRunKernel(const std::string & code, const std::vector<const GeoMapf *> & maps, const std::vector<std::string> & names,
                                  const std::map<std::string,std::string> & options, const std::function<bool()> & cancelled)
{
    using namespace fhk;
    FHKernelResult res;
    Program pr;
    std::string gpu = "auto";
    for(const auto & kv : options)
    {
        if(kv.first == "iterations") pr.iterations = std::max(1,std::atoi(kv.second.c_str()));
        else if(kv.first == "gpu") gpu = kv.second;
        else
        {
            char * end = nullptr;
            double v = std::strtod(kv.second.c_str(),&end);
            if(end != kv.second.c_str()) pr.constants[kv.first] = v;
        }
    }
    if(maps.empty() || maps[0] == nullptr)
    {
        res.error = "A kernel needs at least one map";
        return res;
    }
    Grid g;
    g.rows = maps[0]->nrRows();
    g.cols = maps[0]->nrCols();
    g.west = maps[0]->west();
    g.north = maps[0]->north();
    g.dx = maps[0]->cellSizeX();
    g.dy = maps[0]->cellSizeY();
    for(size_t i = 0; i < maps.size(); i++)
    {
        if(maps[i] == nullptr || maps[i]->nrRows() != g.rows || maps[i]->nrCols() != g.cols)
        {
            res.error = "The maps of a kernel must have the same rows and columns (map " + std::to_string(i + 1) + " differs)";
            return res;
        }
        std::string n = i < names.size() && !names[i].empty()? names[i] : std::string(1,(char)('a' + (int)(i % 26)));
        Field f;
        f.name = n;
        f.input = (int)(i);
        pr.fields.push_back(f);
    }
    Parser ps(code,pr);
    if(!ps.Parse())
    {
        res.error = "Kernel: " + ps.Error();
        return res;
    }
    //the start values: the input maps (missing as NaN), new maps 0
    size_t cells = (size_t)(g.rows) * (size_t)(g.cols);
    std::vector<std::vector<float>> values(pr.fields.size());
    for(size_t f = 0; f < pr.fields.size(); f++)
    {
        values[f].assign(cells,0.0f);
        if(pr.fields[f].input >= 0)
        {
            const GeoMapf * m = maps[(size_t)(pr.fields[f].input)];
            for(int r = 0; r < g.rows; r++)
            {
                for(int c = 0; c < g.cols; c++)
                {
                    float v = m->data[r][c];
                    values[f][(size_t)(r) * (size_t)(g.cols) + (size_t)(c)] = pcr::isMV(v)? std::numeric_limits<float>::quiet_NaN() : v;
                }
            }
        }
    }
    res.last = pr.fields[(size_t)(pr.statements.back().field)].name;
    bool done = false;
    if(gpu != "off")
    {
        std::string err;
        done = RunGpu(pr,g,values,err);
        if(done)
        {
            res.device = "GPU";
        }else if(gpu == "on")
        {
            res.error = err;
            return res;
        }else
        {
            res.warning = "The kernel runs on the CPU (" + err + "): slower than on a GPU";
        }
    }
    if(!done)
    {
        RunCpu(pr,g,values,cancelled);
        res.device = "CPU";
    }
    for(size_t f = 0; f < pr.fields.size(); f++)
    {
        if(!pr.fields[f].assigned) continue;
        GeoMapf * m = maps[0]->GetCopy();
        for(int r = 0; r < g.rows; r++)
        {
            for(int c = 0; c < g.cols; c++)
            {
                float v = values[f][(size_t)(r) * (size_t)(g.cols) + (size_t)(c)];
                if(std::isfinite(v)) m->data[r][c] = v;
                else pcr::setMV(m->data[r][c]);
            }
        }
        res.names.push_back(pr.fields[f].name);
        res.maps.push_back(m);
    }
    return res;
}


std::string FHKernelDevice()
{
    fhk::GpuKernelContext & gc = fhk::GpuContext();
    if(!gc.tried)
    {
        // a tiny kernel to find out
        float d[1] = {0};
        GeoMapf one(d,1,1,0.0f,0.0f,1.0f,-1.0f,"");
        FHKernelResult r = FHRunKernel("out = a + 1",{&one},{"a"},{});
        for(GeoMapf * x : r.maps) delete x;
    }
    return gc.ok? std::string("GPU") : "CPU (" + gc.error + ")";
}

bool FHWithGpu(const std::function<bool(fhcompute::Device &, std::string &)> & f, std::string & err)
{
#if FF_HAS_FULLFLOOD_GPU || FH_HAS_WEBGPU
    fhk::GpuKernelContext & gc = fhk::GpuContext();
    std::lock_guard<std::mutex> lock(gc.mutex);
    fhk::InitGpu(gc);
    if(!gc.ok)
    {
        err = gc.error.empty()? std::string("No GPU") : gc.error;
        return false;
    }
    return f(*gc.dev,err);
#else
    (void)(f);
    err = "this build has no GPU support";
    return false;
#endif
}

bool FHIsSoftwareGpu(const std::string & device_name)
{
    std::string d = device_name;
    for(char & ch : d) ch = (char)(std::tolower((unsigned char)(ch)));
    for(const char * k : {"llvmpipe","lavapipe","softpipe","swiftshader","software","basic render"})
        if(d.find(k) != std::string::npos) return true;
    return false;
}

bool FHWithFastGpu(const std::function<bool(fhcompute::Device &, std::string &)> & f, std::string & err)
{
    return FHWithGpu([&](fhcompute::Device & d, std::string & e) -> bool
    {
        if(FHIsSoftwareGpu(d.GetInfo().device)) { e = "only a software GPU (" + d.GetInfo().device + "), slower than the CPU"; return false; }
        return f(d,e);
    },err);
}

bool FHJumpFloodGpu(const std::vector<int> & nearest, int rows, int cols, double dx, double dy, const std::vector<int> & steps,
                    std::vector<int> & out, std::string & err)
{
    return fhk::JumpFloodGpu(nearest,rows,cols,dx,dy,steps,out,err);
}
