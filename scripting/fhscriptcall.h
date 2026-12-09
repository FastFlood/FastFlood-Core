#ifndef FHSCRIPTCALL_H
#define FHSCRIPTCALL_H

// The functions and methods of C++ registered with AngelScript, in the calling convention the platform supports.
//
// AngelScript calls C++ natively (asCALL_CDECL, asCALL_THISCALL, ...) with code of its own for every processor and ABI.
// Where it has none (WebAssembly, and any build with AS_MAX_PORTABILITY) it only calls functions of the generic
// convention, void f(asIScriptGeneric *), which read their arguments from the script engine. Those wrappers are made
// here by the compiler, from the same function pointer as the native registration: one registration, both ways.
//
//   engine->RegisterGlobalFunction("Map@ Slope(const Map &in)", FH_SCRIPT_FUNCTIONPR(Slope,(const Map &),Map *));
//   engine->RegisterObjectMethod("Map", "int Rows() const", FH_SCRIPT_METHOD(Map,nrRows));
//
// Every macro gives the two arguments of a registration, the function and its calling convention:
//
//   FH_SCRIPT_FUNCTION(f)                  asFUNCTION(f), asCALL_CDECL
//   FH_SCRIPT_FUNCTIONPR(f,params,ret)     asFUNCTIONPR(f,params,ret), asCALL_CDECL           (an overload of f)
//   FH_SCRIPT_METHOD(C,m)                  asMETHOD(C,m), asCALL_THISCALL
//   FH_SCRIPT_METHODPR(C,m,params,ret)     asMETHODPR(C,m,params,ret), asCALL_THISCALL        (params may end in const)
//   FH_SCRIPT_OBJLAST(f)                   asFUNCTION(f), asCALL_CDECL_OBJLAST                 (the object last)
//   FH_SCRIPT_OBJLASTPR(f,params,ret)      asFUNCTIONPR(f,params,ret), asCALL_CDECL_OBJLAST
//   FH_SCRIPT_OBJFIRST(f)                  asFUNCTION(f), asCALL_CDECL_OBJFIRST                (the object first)
//   FH_SCRIPT_OBJFIRSTPR(f,params,ret)     asFUNCTIONPR(f,params,ret), asCALL_CDECL_OBJFIRST
//   FH_SCRIPT_METHOD_ASGLOBAL(C,m)         asMETHOD(C,m), asCALL_THISCALL_ASGLOBAL             (the object: auxiliary)
//   FH_SCRIPT_METHODPR_ASGLOBAL(C,m,p,r)   asMETHODPR(C,m,p,r), asCALL_THISCALL_ASGLOBAL
//
// Helpers that register many functions of one convention take the pointer and the convention apart:
//
//   auto m = [&](const char * decl, const asSFuncPtr & f) { engine->RegisterObjectMethod("Table",decl,f,FH_SCRIPT_CONV_OBJLAST); };
//   m("int Rows() const",FH_SCRIPT_PTR_OBJLAST(Rows));
//
//   FH_SCRIPT_PTR_FUNCTION(f) / FH_SCRIPT_PTR_FUNCTIONPR(f,p,r)  with FH_SCRIPT_CONV_CDECL
//   FH_SCRIPT_PTR_OBJLAST(f)  / FH_SCRIPT_PTR_OBJLASTPR(f,p,r)   with FH_SCRIPT_CONV_OBJLAST
//   FH_SCRIPT_PTR_OBJFIRST(f) / FH_SCRIPT_PTR_OBJFIRSTPR(f,p,r)  with FH_SCRIPT_CONV_OBJFIRST
//   FH_SCRIPT_PTR_METHOD(C,m) / FH_SCRIPT_PTR_METHODPR(C,m,p,r)  with FH_SCRIPT_CONV_THISCALL
//
// FH_SCRIPT_GENERIC_CALLS is 1 where the generic convention is used: WebAssembly, AS_MAX_PORTABILITY (the CMake option
// FH_MAX_COMPATIBILITY defines it for the engine and for this code), or FH_SCRIPT_FORCE_GENERIC. Elsewhere the native
// calls are kept: they are faster, and nothing changes for the programs of the desktop.
//
// How the generic wrapper reads a call: the value of every argument is found from GetAddressOfArg(i) and the declaration
// of the parameter (a reference or a handle holds an address; an object by value and a primitive are there), then
// given to the C++ function as its parameter type wants it (ArgValue, Arg); the value of the return is constructed at
// GetAddressOfReturnLocation (a reference and a handle as an address). Variable arguments (?&) are two parameters in C++ and one
// in the script: those functions are registered in the generic convention themselves.

#include "angelscript/angelscript.h"

#include <cstddef>
#include <new>
#include <tuple>
#include <type_traits>
#include <utility>

#if defined(AS_MAX_PORTABILITY) || defined(__EMSCRIPTEN__) || defined(FH_SCRIPT_FORCE_GENERIC)
#define FH_SCRIPT_GENERIC_CALLS 1
#else
#define FH_SCRIPT_GENERIC_CALLS 0
#endif

namespace fhscriptcall
{

// the object of a method call. (windows.h defines GetObject as GetObjectA or GetObjectW: asIScriptGeneric::GetObject has
// that name where windows.h came before angelscript.h, and its own where it came after or something undefined it. The
// one the class has is taken, whatever the order of the includes.)
#pragma push_macro("GetObject")
#undef GetObject
template<typename G> auto ObjectOf(G * g, int) -> decltype(g->GetObject()) { return g->GetObject(); }
template<typename G> auto ObjectOf(G * g, long) -> decltype(g->GetObjectA()) { return g->GetObjectA(); }
template<typename G> auto ObjectOf(G * g, ...) -> decltype(g->GetObjectW()) { return g->GetObjectW(); }
#pragma pop_macro("GetObject")

// a value of type T as the engine has it in an argument or return slot (a reference: its address)
template <typename T> struct Proxy
{
    T value;
    explicit Proxy(T v) : value(static_cast<T>(v)) {}
    Proxy(const Proxy &) = delete;
    Proxy & operator=(const Proxy &) = delete;
};

// the address of the value of argument i: of the object for an object (by value or by reference), of the handle for
// a handle, of the variable for a reference (&in, &out, &inout, ?&), of the value for a primitive
inline void * ArgValue(asIScriptGeneric * g, std::size_t i)
{
    void * a = g->GetAddressOfArg(static_cast<asUINT>(i));
    int type = 0;
    asDWORD flags = 0;
    g->GetFunction()->GetParam(static_cast<asUINT>(i),&type,&flags);
    // (a reference and a handle hold an address in the slot of the argument; an object by value is already found)
    if((flags & asTM_INOUTREF) != 0 || (type & asTYPEID_OBJHANDLE) != 0) return *static_cast<void **>(a);
    return a;
}

// argument i of the call, as the parameter type T of the C++ function wants it (an lvalue: it binds to T, T& or const T&).
// The C++ type and the declaration of the script need not pass it the same way: a std::string by value for a
// "const string &in", a pointer for a "Map &in" or a handle, a reference for a value: what the native calls of a
// platform allow by its conventions, the generic call does from what it knows of the declaration.
template <typename T> inline decltype(auto) Arg(asIScriptGeneric * g, std::size_t i)
{
    void * v = ArgValue(g,i);
    if constexpr(std::is_pointer_v<T>)
    {
        // (a pointer: to the object, the handle's object, or the variable of a reference)
        return static_cast<T>(v);
    }
    else
    {
        return (*static_cast<std::remove_reference_t<T> *>(v));
    }
}

// the object of the call (OBJFIRST, OBJLAST) as the parameter T: a pointer or a reference
template <typename T> inline T Object(void * p)
{
    if constexpr(std::is_pointer_v<T>)
    {
        return static_cast<T>(p);
    }
    else
    {
        static_assert(std::is_reference_v<T>,"the object of OBJFIRST / OBJLAST is a pointer or a reference");
        return *static_cast<std::remove_reference_t<T> *>(p);
    }
}

// calls f and gives its value to the engine
template <typename R, typename Fn> inline void Return(asIScriptGeneric * g, Fn && f)
{
    if constexpr(std::is_void_v<R>)
    {
        f();
    }
    else
    {
        new (g->GetAddressOfReturnLocation()) Proxy<R>(f());
    }
}

template <typename... P> using Nth = std::tuple<P...>;
template <std::size_t I, typename... P> using ParamT = std::tuple_element_t<I,Nth<P...>>;

// --- functions (asCALL_CDECL) ------------------------------------------------------------------------------------------
template <auto F, typename Sig = decltype(F)> struct CDecl;

// --- methods (asCALL_THISCALL; the class C of the registration: a method of a base class is called on a C) -------------
template <typename C, auto F, typename Sig = decltype(F)> struct Method;
template <typename C, auto F, typename Sig = decltype(F)> struct MethodAsGlobal;

// --- functions of an object: the object as the last or the first parameter (asCALL_CDECL_OBJLAST / OBJFIRST) ------------
template <auto F, typename Sig = decltype(F)> struct ObjLast;
template <auto F, typename Sig = decltype(F)> struct ObjFirst;

// (every form for both noexcept and not: noexcept is part of the type of a function since C++17)
#define FHSCRIPTCALL_FUNCTIONS(NOEXCEPT)                                                                                   \
template <auto F, typename R, typename... A> struct CDecl<F,R (*)(A...) NOEXCEPT>                                          \
{                                                                                                                          \
    static void Call(asIScriptGeneric * g) { Invoke(g,std::index_sequence_for<A...>{}); }                                  \
    template <std::size_t... I> static void Invoke(asIScriptGeneric * g, std::index_sequence<I...>)                       \
    {                                                                                                                      \
        (void)(g);                                                                                                         \
        Return<R>(g,[&]() -> R { return F(Arg<A>(g,I)...); });                                                             \
    }                                                                                                                      \
};                                                                                                                         \
template <auto F, typename R, typename... P> struct ObjLast<F,R (*)(P...) NOEXCEPT>                                       \
{                                                                                                                          \
    static_assert(sizeof...(P) >= 1,"OBJLAST: the object is the last parameter");                                         \
    static void Call(asIScriptGeneric * g) { Invoke(g,std::make_index_sequence<sizeof...(P) - 1>{}); }                    \
    template <std::size_t... I> static void Invoke(asIScriptGeneric * g, std::index_sequence<I...>)                       \
    {                                                                                                                      \
        Return<R>(g,[&]() -> R {                                                                                           \
            return F(Arg<ParamT<I,P...>>(g,I)...,Object<ParamT<sizeof...(P) - 1,P...>>(ObjectOf(g,0))); });             \
    }                                                                                                                      \
};                                                                                                                         \
template <auto F, typename R, typename... P> struct ObjFirst<F,R (*)(P...) NOEXCEPT>                                      \
{                                                                                                                          \
    static_assert(sizeof...(P) >= 1,"OBJFIRST: the object is the first parameter");                                       \
    static void Call(asIScriptGeneric * g) { Invoke(g,std::make_index_sequence<sizeof...(P) - 1>{}); }                    \
    template <std::size_t... I> static void Invoke(asIScriptGeneric * g, std::index_sequence<I...>)                       \
    {                                                                                                                      \
        Return<R>(g,[&]() -> R {                                                                                           \
            return F(Object<ParamT<0,P...>>(ObjectOf(g,0)),Arg<ParamT<I + 1,P...>>(g,I)...); });                        \
    }                                                                                                                      \
};

#define FHSCRIPTCALL_METHODS(CONST,NOEXCEPT)                                                                               \
template <typename C, auto F, typename B, typename R, typename... A> struct Method<C,F,R (B::*)(A...) CONST NOEXCEPT>      \
{                                                                                                                          \
    static void Call(asIScriptGeneric * g) { Invoke(g,std::index_sequence_for<A...>{}); }                                  \
    template <std::size_t... I> static void Invoke(asIScriptGeneric * g, std::index_sequence<I...>)                       \
    {                                                                                                                      \
        C * self = static_cast<C *>(ObjectOf(g,0));                                                                       \
        Return<R>(g,[&]() -> R { return (self->*F)(Arg<A>(g,I)...); });                                                    \
    }                                                                                                                      \
};                                                                                                                         \
template <typename C, auto F, typename B, typename R, typename... A> struct MethodAsGlobal<C,F,R (B::*)(A...) CONST NOEXCEPT> \
{                                                                                                                          \
    static void Call(asIScriptGeneric * g) { Invoke(g,std::index_sequence_for<A...>{}); }                                  \
    template <std::size_t... I> static void Invoke(asIScriptGeneric * g, std::index_sequence<I...>)                       \
    {                                                                                                                      \
        C * self = static_cast<C *>(g->GetAuxiliary());                                                                    \
        Return<R>(g,[&]() -> R { return (self->*F)(Arg<A>(g,I)...); });                                                    \
    }                                                                                                                      \
};

FHSCRIPTCALL_FUNCTIONS()
FHSCRIPTCALL_FUNCTIONS(noexcept)
FHSCRIPTCALL_METHODS(,)
FHSCRIPTCALL_METHODS(const,)
FHSCRIPTCALL_METHODS(,noexcept)
FHSCRIPTCALL_METHODS(const,noexcept)

#undef FHSCRIPTCALL_FUNCTIONS
#undef FHSCRIPTCALL_METHODS

} // namespace fhscriptcall

#if FH_SCRIPT_GENERIC_CALLS

#define FH_SCRIPT_FUNCTION(f)                  asFUNCTION((::fhscriptcall::CDecl<f>::Call)), asCALL_GENERIC
#define FH_SCRIPT_FUNCTIONPR(f,p,r)            asFUNCTION((::fhscriptcall::CDecl<static_cast<r (*)p>(f)>::Call)), asCALL_GENERIC
#define FH_SCRIPT_METHOD(c,m)                  asFUNCTION((::fhscriptcall::Method<c,&c::m>::Call)), asCALL_GENERIC
#define FH_SCRIPT_METHODPR(c,m,p,r)            asFUNCTION((::fhscriptcall::Method<c,static_cast<r (c::*)p>(&c::m)>::Call)), asCALL_GENERIC
#define FH_SCRIPT_OBJLAST(f)                   asFUNCTION((::fhscriptcall::ObjLast<f>::Call)), asCALL_GENERIC
#define FH_SCRIPT_OBJLASTPR(f,p,r)             asFUNCTION((::fhscriptcall::ObjLast<static_cast<r (*)p>(f)>::Call)), asCALL_GENERIC
#define FH_SCRIPT_OBJFIRST(f)                  asFUNCTION((::fhscriptcall::ObjFirst<f>::Call)), asCALL_GENERIC
#define FH_SCRIPT_OBJFIRSTPR(f,p,r)            asFUNCTION((::fhscriptcall::ObjFirst<static_cast<r (*)p>(f)>::Call)), asCALL_GENERIC
#define FH_SCRIPT_METHOD_ASGLOBAL(c,m)         asFUNCTION((::fhscriptcall::MethodAsGlobal<c,&c::m>::Call)), asCALL_GENERIC
#define FH_SCRIPT_METHODPR_ASGLOBAL(c,m,p,r)   asFUNCTION((::fhscriptcall::MethodAsGlobal<c,static_cast<r (c::*)p>(&c::m)>::Call)), asCALL_GENERIC

#define FH_SCRIPT_PTR_FUNCTION(f)              asFUNCTION((::fhscriptcall::CDecl<f>::Call))
#define FH_SCRIPT_PTR_FUNCTIONPR(f,p,r)        asFUNCTION((::fhscriptcall::CDecl<static_cast<r (*)p>(f)>::Call))
#define FH_SCRIPT_PTR_OBJLAST(f)               asFUNCTION((::fhscriptcall::ObjLast<f>::Call))
#define FH_SCRIPT_PTR_OBJLASTPR(f,p,r)         asFUNCTION((::fhscriptcall::ObjLast<static_cast<r (*)p>(f)>::Call))
#define FH_SCRIPT_PTR_OBJFIRST(f)              asFUNCTION((::fhscriptcall::ObjFirst<f>::Call))
#define FH_SCRIPT_PTR_OBJFIRSTPR(f,p,r)        asFUNCTION((::fhscriptcall::ObjFirst<static_cast<r (*)p>(f)>::Call))
#define FH_SCRIPT_PTR_METHOD(c,m)              asFUNCTION((::fhscriptcall::Method<c,&c::m>::Call))
#define FH_SCRIPT_PTR_METHODPR(c,m,p,r)        asFUNCTION((::fhscriptcall::Method<c,static_cast<r (c::*)p>(&c::m)>::Call))
#define FH_SCRIPT_CONV_CDECL                   asCALL_GENERIC
#define FH_SCRIPT_CONV_OBJLAST                 asCALL_GENERIC
#define FH_SCRIPT_CONV_OBJFIRST                asCALL_GENERIC
#define FH_SCRIPT_CONV_THISCALL                asCALL_GENERIC

#else

#define FH_SCRIPT_FUNCTION(f)                  asFUNCTION(f), asCALL_CDECL
#define FH_SCRIPT_FUNCTIONPR(f,p,r)            asFUNCTIONPR(f,p,r), asCALL_CDECL
#define FH_SCRIPT_METHOD(c,m)                  asMETHOD(c,m), asCALL_THISCALL
#define FH_SCRIPT_METHODPR(c,m,p,r)            asMETHODPR(c,m,p,r), asCALL_THISCALL
#define FH_SCRIPT_OBJLAST(f)                   asFUNCTION(f), asCALL_CDECL_OBJLAST
#define FH_SCRIPT_OBJLASTPR(f,p,r)             asFUNCTIONPR(f,p,r), asCALL_CDECL_OBJLAST
#define FH_SCRIPT_OBJFIRST(f)                  asFUNCTION(f), asCALL_CDECL_OBJFIRST
#define FH_SCRIPT_OBJFIRSTPR(f,p,r)            asFUNCTIONPR(f,p,r), asCALL_CDECL_OBJFIRST
#define FH_SCRIPT_METHOD_ASGLOBAL(c,m)         asMETHOD(c,m), asCALL_THISCALL_ASGLOBAL
#define FH_SCRIPT_METHODPR_ASGLOBAL(c,m,p,r)   asMETHODPR(c,m,p,r), asCALL_THISCALL_ASGLOBAL

#define FH_SCRIPT_PTR_FUNCTION(f)              asFUNCTION(f)
#define FH_SCRIPT_PTR_FUNCTIONPR(f,p,r)        asFUNCTIONPR(f,p,r)
#define FH_SCRIPT_PTR_OBJLAST(f)               asFUNCTION(f)
#define FH_SCRIPT_PTR_OBJLASTPR(f,p,r)         asFUNCTIONPR(f,p,r)
#define FH_SCRIPT_PTR_OBJFIRST(f)              asFUNCTION(f)
#define FH_SCRIPT_PTR_OBJFIRSTPR(f,p,r)        asFUNCTIONPR(f,p,r)
#define FH_SCRIPT_PTR_METHOD(c,m)              asMETHOD(c,m)
#define FH_SCRIPT_PTR_METHODPR(c,m,p,r)        asMETHODPR(c,m,p,r)
#define FH_SCRIPT_CONV_CDECL                   asCALL_CDECL
#define FH_SCRIPT_CONV_OBJLAST                 asCALL_CDECL_OBJLAST
#define FH_SCRIPT_CONV_OBJFIRST                asCALL_CDECL_OBJFIRST
#define FH_SCRIPT_CONV_THISCALL                asCALL_THISCALL

#endif

#endif // FHSCRIPTCALL_H
