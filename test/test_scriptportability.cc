// The calls from scripts to C++ in both conventions (scripting/fhscriptcall.h): the generic wrappers, made by the
// compiler from the native function pointers, are checked here on every platform (not only where they are used:
// WebAssembly and FH_MAX_COMPATIBILITY), on an engine of their own, for every form: functions, methods, const
// methods, the object first or last, a method as a global function; numbers, booleans, strings by value and by
// reference, &out, references and handles returned. And in the build that uses them, every registration of the
// program must succeed.

#include <gtest/gtest.h>
#include <cstring>
#include <string>
#include "test_helpers.h"
#include "scripting/scriptmanager.h"
#include "scripting/fhscriptcall.h"
#include "app/glbuiscript.h"
#include "app/fh/hazardmodels.h"

namespace
{

// a small reference type of the script (the counting of AngelScript)
struct Counter
{
    int refs = 1;
    double value = 0.0;
    std::string name = "counter";
    void AddRef() { refs++; }
    void Release() { if(--refs == 0) delete this; }
    double Add(double d) { value += d; return value; }
    double Get() const { return value; }
    const std::string & Name() const { return name; }
    void SetName(const std::string & n) { name = n; }
    Counter * Self() { AddRef(); return this; }
};
Counter * MakeCounter() { return new Counter(); }
double Scaled(Counter * c, double f) { return c->value * f; }                 // the object first
std::string Describe(int digits, const Counter & c) { return c.name + ":" + std::to_string((int)(c.value * digits)); }  // last
int AddInts(int a, int b) { return a + b; }
float Half(float f) noexcept { return f * 0.5f; }
bool IsLong(std::string s) { return s.size() > 5; }                           // a string by value
std::string Join(const std::string & a, const std::string & b) { return a + "-" + b; }
void Split(double v, int & whole, double & part) { whole = (int)(v); part = v - whole; }   // &out
long long Big(long long a) { return a * 1000000LL; }
// (the C++ type and the declaration need not pass the same way, as with native calls)
int Len(std::string s) { return (int)(s.size()); }                       // by value, declared "const string &in"
std::string Echo(const std::string & s) { return s + "!"; }              // by reference, declared "string"
double ValueOf(Counter * c) { return c->value; }                          // a pointer, declared "const Counter &in"

// a method as a global function: the object is given at registration
struct Settings
{
    int level = 3;
    int Level() const { return level; }
    void SetLevel(int l) { level = l; }
};
Settings g_settings;

std::string g_out;
void Out(const std::string & s) { g_out += s + "\n"; }

// registers everything with the generic wrappers (asCALL_GENERIC), whatever the build, and runs the script
std::string RunGeneric(const std::string & code, std::string & errors)
{
    asIScriptEngine * e = asCreateScriptEngine();
    e->SetMessageCallback(asFUNCTION(+[](const asSMessageInfo * m, void * p) {
        *static_cast<std::string *>(p) += std::string(m->message) + "\n"; }),&errors,asCALL_CDECL);
    RegisterStdString(e);
    using namespace fhscriptcall;
    int r = 0;
    auto ok = [&](int x) { if(x < 0) errors += "registration failed: " + std::to_string(x) + "\n"; };
    ok(e->RegisterGlobalFunction("void Out(const string &in)",asFUNCTION((CDecl<Out>::Call)),asCALL_GENERIC));
    ok(e->RegisterObjectType("Counter",0,asOBJ_REF));
    ok(e->RegisterObjectBehaviour("Counter",asBEHAVE_FACTORY,"Counter@ f()",asFUNCTION((CDecl<MakeCounter>::Call)),asCALL_GENERIC));
    ok(e->RegisterObjectBehaviour("Counter",asBEHAVE_ADDREF,"void f()",asFUNCTION((Method<Counter,&Counter::AddRef>::Call)),asCALL_GENERIC));
    ok(e->RegisterObjectBehaviour("Counter",asBEHAVE_RELEASE,"void f()",asFUNCTION((Method<Counter,&Counter::Release>::Call)),asCALL_GENERIC));
    ok(e->RegisterObjectMethod("Counter","double Add(double)",asFUNCTION((Method<Counter,&Counter::Add>::Call)),asCALL_GENERIC));
    ok(e->RegisterObjectMethod("Counter","double Get() const",asFUNCTION((Method<Counter,&Counter::Get>::Call)),asCALL_GENERIC));
    ok(e->RegisterObjectMethod("Counter","const string & Name() const",asFUNCTION((Method<Counter,&Counter::Name>::Call)),asCALL_GENERIC));
    ok(e->RegisterObjectMethod("Counter","void SetName(const string &in)",asFUNCTION((Method<Counter,&Counter::SetName>::Call)),asCALL_GENERIC));
    ok(e->RegisterObjectMethod("Counter","Counter@ Self()",asFUNCTION((Method<Counter,&Counter::Self>::Call)),asCALL_GENERIC));
    ok(e->RegisterObjectMethod("Counter","double Scaled(double)",asFUNCTION((ObjFirst<Scaled>::Call)),asCALL_GENERIC));
    ok(e->RegisterGlobalFunction("double ValueOf(const Counter &in)",asFUNCTION((CDecl<ValueOf>::Call)),asCALL_GENERIC));
    ok(e->RegisterObjectMethod("Counter","string Describe(int)",asFUNCTION((ObjLast<Describe>::Call)),asCALL_GENERIC));
    ok(e->RegisterGlobalFunction("int AddInts(int, int)",asFUNCTION((CDecl<AddInts>::Call)),asCALL_GENERIC));
    ok(e->RegisterGlobalFunction("float Half(float)",asFUNCTION((CDecl<Half>::Call)),asCALL_GENERIC));
    ok(e->RegisterGlobalFunction("bool IsLong(string)",asFUNCTION((CDecl<IsLong>::Call)),asCALL_GENERIC));
    ok(e->RegisterGlobalFunction("string Join(const string &in, const string &in)",asFUNCTION((CDecl<Join>::Call)),asCALL_GENERIC));
    ok(e->RegisterGlobalFunction("void Split(double, int &out, double &out)",asFUNCTION((CDecl<Split>::Call)),asCALL_GENERIC));
    ok(e->RegisterGlobalFunction("int64 Big(int64)",asFUNCTION((CDecl<Big>::Call)),asCALL_GENERIC));
    ok(e->RegisterGlobalFunction("int Len(const string &in)",asFUNCTION((CDecl<Len>::Call)),asCALL_GENERIC));
    ok(e->RegisterGlobalFunction("string Echo(string)",asFUNCTION((CDecl<Echo>::Call)),asCALL_GENERIC));
    ok(e->RegisterGlobalFunction("int Level()",asFUNCTION((MethodAsGlobal<Settings,&Settings::Level>::Call)),asCALL_GENERIC,&g_settings));
    ok(e->RegisterGlobalFunction("void SetLevel(int)",asFUNCTION((MethodAsGlobal<Settings,&Settings::SetLevel>::Call)),asCALL_GENERIC,&g_settings));
    (void)(r);
    asIScriptModule * mod = e->GetModule("test",asGM_ALWAYS_CREATE);
    mod->AddScriptSection("test",code.c_str());
    g_out.clear();
    if(mod->Build() >= 0)
    {
        asIScriptContext * ctx = e->CreateContext();
        ctx->Prepare(mod->GetFunctionByDecl("void main()"));
        if(ctx->Execute() != asEXECUTION_FINISHED) errors += std::string("exception: ") + (ctx->GetExceptionString()? ctx->GetExceptionString() : "") + "\n";
        ctx->Release();
    }
    e->ShutDownAndRelease();
    return g_out;
}

} // namespace

TEST(ScriptPortability, GenericWrappersCallEveryForm)
{
    std::string errors;
    std::string out = RunGeneric(R"(
void main()
{
    Out("" + AddInts(40, 2));
    Out("" + Half(5.0f));
    Out(IsLong("short") ? "long" : "not long");
    Out(Join("flood", "map"));
    int w; double p;
    Split(3.25, w, p);
    Out(w + " " + p);
    Out("" + Big(7));
    Counter c;
    c.Add(1.5);
    c.Add(2.0);
    Out("" + c.Get());
    c.SetName("river");
    Out(c.Name());
    Counter@ s = c.Self();
    Out("" + s.Scaled(2.0));
    Out(c.Describe(10));
    SetLevel(7);
    Out("" + Level());
    Out("" + Len("river"));
    Out(Echo("flood"));
    Out("" + ValueOf(c));
}
)",errors);
    EXPECT_EQ(errors,"");
    EXPECT_EQ(out,"42\n2.5\nnot long\nflood-map\n3 0.25\n7000000\n3.5\nriver\n7\nriver:35\n7\n5\nflood!\n3.5\n");
}

TEST(ScriptPortability, TheConventionMatchesTheEngine)
{
    // (the engine without native calls and the code that registers generic wrappers go together)
    bool engine_generic = std::strstr(asGetLibraryOptions(),"AS_MAX_PORTABILITY") != nullptr;
    EXPECT_EQ(engine_generic,FH_SCRIPT_GENERIC_CALLS == 1) << asGetLibraryOptions();
}

TEST(ScriptPortability, EveryRegistrationSucceeds)
{
    FHTestInit();
    RegisterDefaultDataTypes();
    RegisterHazardModelTools();
    RegisterUIToScriptEngine(GetorInitGlobalScriptEngine().get());
    std::lock_guard<std::mutex> l(ScriptRegistrationErrorsMutex());
    std::string all;
    for(const std::string & e : ScriptRegistrationErrors()) all += e + "\n";
    EXPECT_TRUE(ScriptRegistrationErrors().empty()) << all;
}
