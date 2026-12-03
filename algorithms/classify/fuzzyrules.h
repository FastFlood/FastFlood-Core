#ifndef FHALG_FUZZYRULES_H
#define FHALG_FUZZYRULES_H

/*
 * A system of fuzzy rules (in the spirit of r.fuzzy.system) for gradual classes such as wetlands or ecotones:
 *  - sets of every variable as trapezoids (a, b, c, d: 0 below a, rising to 1 at b, 1 to c, falling to 0 at d; a
 *    triangle when b = c), written as   slope: flat = 0 0 2 5; steep = 10 20 90 90  (sets separated by ; or ,)
 *  - rules that give a class from the sets, with AND (&, the minimum), OR (|, the maximum), NOT (!, 1 - x) and
 *    brackets, written as   wetland = slope.flat & wetness.high;   ridge = !wetness.high & slope.steep  (; or ,)
 * Every cell gets the class of the rule with the highest truth (0 when none is above a threshold), that truth, and the
 * truth of every rule.
 */

#include <vector>
#include <string>
#include <map>
#include <sstream>
#include <cmath>
#include <algorithm>
#include <cctype>

namespace fhalg
{

struct FuzzySet { double a = 0, b = 0, c = 0, d = 0; };

inline double FuzzyValue(const FuzzySet & s, double x)
{
    if(!std::isfinite(x)) return NAN;
    if(x < s.a || x > s.d) return 0.0;
    if(x < s.b) return s.b > s.a? (x - s.a) / (s.b - s.a) : 1.0;
    if(x <= s.c) return 1.0;
    return s.d > s.c? (s.d - x) / (s.d - s.c) : 1.0;
}

inline std::string FTrim(const std::string & s) { size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n"); return a == std::string::npos? std::string() : s.substr(a,b - a + 1); }

// the sets: "var: name = a b c d; name = a b c d" (lines or | between variables)
inline bool ParseFuzzySets(const std::string & text, std::map<std::string,std::map<std::string,FuzzySet>> & sets, std::string & err)
{
    std::string t = text;
    std::replace(t.begin(),t.end(),'\n','|');
    std::stringstream ss(t);
    std::string var;
    while(std::getline(ss,var,'|'))
    {
        var = FTrim(var);
        if(var.empty()) continue;
        size_t colon = var.find(':');
        if(colon == std::string::npos) { err = "A variable needs 'name: set = a b c d; ...': " + var; return false; }
        std::string vname = FTrim(var.substr(0,colon));
        std::string defs = var.substr(colon + 1);
        std::replace(defs.begin(),defs.end(),',',';');
        std::stringstream sd(defs);
        std::string def;
        while(std::getline(sd,def,';'))
        {
            def = FTrim(def);
            if(def.empty()) continue;
            size_t eq = def.find('=');
            if(eq == std::string::npos) { err = "A set needs 'name = a b c d': " + def; return false; }
            std::string sname = FTrim(def.substr(0,eq));
            std::stringstream ns(def.substr(eq + 1));
            std::vector<double> v;
            double x;
            while(ns >> x) v.push_back(x);
            FuzzySet f;
            if(v.size() == 3) { f.a = v[0]; f.b = f.c = v[1]; f.d = v[2]; }
            else if(v.size() == 4) { f.a = v[0]; f.b = v[1]; f.c = v[2]; f.d = v[3]; }
            else { err = "A set has 3 (triangle) or 4 (trapezoid) numbers: " + def; return false; }
            if(!(f.a <= f.b && f.b <= f.c && f.c <= f.d)) { err = "The numbers of a set rise: " + def; return false; }
            sets[vname][sname] = f;
        }
    }
    return true;
}

// a rule as a small expression tree
struct FuzzyNode
{
    char op = 0;                     // 0: a set, '&', '|', '!'
    std::string var, set;
    std::vector<FuzzyNode> kids;
};

struct FuzzyParser
{
    std::string s;
    size_t i = 0;
    std::string err;
    void ws() { while(i < s.size() && std::isspace((unsigned char)(s[i]))) i++; }
    bool term(FuzzyNode & n)
    {
        ws();
        if(i < s.size() && (s[i] == '!' || s[i] == '~')) { i++; FuzzyNode k; if(!term(k)) return false; n.op = '!'; n.kids = {k}; return true; }
        if(i < s.size() && s[i] == '(') { i++; if(!expr(n)) return false; ws(); if(i >= s.size() || s[i] != ')') { err = "A bracket is not closed"; return false; } i++; return true; }
        size_t a = i;
        while(i < s.size() && (std::isalnum((unsigned char)(s[i])) || s[i] == '_' || s[i] == '.')) i++;
        std::string w = s.substr(a,i - a);
        size_t dot = w.find('.');
        if(w.empty() || dot == std::string::npos) { err = "Expected variable.set at '" + s.substr(a,12) + "'"; return false; }
        n.var = w.substr(0,dot); n.set = w.substr(dot + 1);
        return true;
    }
    bool chain(FuzzyNode & n, char op, bool (FuzzyParser::*sub)(FuzzyNode &))
    {
        FuzzyNode first;
        if(!(this->*sub)(first)) return false;
        std::vector<FuzzyNode> parts = {first};
        while(true)
        {
            ws();
            if(i < s.size() && s[i] == op) { i++; if(i < s.size() && s[i] == op) i++; FuzzyNode k; if(!(this->*sub)(k)) return false; parts.push_back(k); }
            else break;
        }
        if(parts.size() == 1) n = parts[0]; else { n.op = op; n.kids = parts; }
        return true;
    }
    bool conj(FuzzyNode & n) { return chain(n,'&',&FuzzyParser::term); }
    bool expr(FuzzyNode & n) { return chain(n,'|',&FuzzyParser::conj); }
};

inline double FuzzyEval(const FuzzyNode & n, const std::map<std::string,double> & truth)
{
    if(n.op == 0) { auto it = truth.find(n.var + "." + n.set); return it == truth.end()? NAN : it->second; }
    if(n.op == '!') return 1.0 - FuzzyEval(n.kids[0],truth);
    double v = n.op == '&'? 1.0 : 0.0;
    for(const FuzzyNode & k : n.kids) { double x = FuzzyEval(k,truth); if(std::isnan(x)) return NAN; v = n.op == '&'? std::min(v,x) : std::max(v,x); }
    return v;
}

struct FuzzyRule { std::string name; FuzzyNode expr; };

// the rules: "class = expression" separated by ; or new lines
inline bool ParseFuzzyRules(const std::string & text, const std::map<std::string,std::map<std::string,FuzzySet>> & sets, std::vector<FuzzyRule> & rules, std::string & err)
{
    std::string t = text;
    std::replace(t.begin(),t.end(),'\n',';');
    std::replace(t.begin(),t.end(),',',';');
    std::stringstream ss(t);
    std::string line;
    while(std::getline(ss,line,';'))
    {
        line = FTrim(line);
        if(line.empty()) continue;
        size_t eq = line.find('=');
        if(eq == std::string::npos) { err = "A rule needs 'class = expression': " + line; return false; }
        FuzzyRule r;
        r.name = FTrim(line.substr(0,eq));
        FuzzyParser p;
        p.s = line.substr(eq + 1);
        if(!p.expr(r.expr)) { err = p.err + " (" + line + ")"; return false; }
        p.ws();
        if(p.i != p.s.size()) { err = "Unexpected '" + p.s.substr(p.i) + "' in " + line; return false; }
        //(every set must exist)
        std::vector<const FuzzyNode *> st = {&r.expr};
        while(!st.empty())
        {
            const FuzzyNode * n = st.back();
            st.pop_back();
            if(n->op == 0)
            {
                auto v = sets.find(n->var);
                if(v == sets.end()) { err = "No variable " + n->var + " (in " + line + ")"; return false; }
                if(v->second.find(n->set) == v->second.end()) { err = "No set " + n->set + " of " + n->var + " (in " + line + ")"; return false; }
            }
            for(const FuzzyNode & k : n->kids) st.push_back(&k);
        }
        rules.push_back(r);
    }
    if(rules.empty()) { err = "No rules"; return false; }
    return true;
}

}

#endif
