#ifndef FHUNICODESCRIPT_H
#define FHUNICODESCRIPT_H

// script functions for text in any language (fhunicode.h): characters instead of bytes

#include <string>
#include <vector>
#include "fhunicode.h"
#include "fhparallel.h"
#include "fhscriptcall.h"

namespace fhutf8s
{

inline int Utf8Length(const std::string & s) { return (int)(fhutf8::Decode(s).size()); }
inline std::string Utf8Substr(const std::string & s, int start, int count)
{
    std::vector<char32_t> v = fhutf8::Decode(s);
    int n = (int)(v.size());
    if(start < 0) start = std::max(0,n + start);
    if(start >= n) return "";
    int end = count < 0? n : std::min(n,start + count);
    return fhutf8::Encode(std::vector<char32_t>(v.begin() + start,v.begin() + end));
}
inline std::string Utf8Upper(const std::string & s) { return fhutf8::ToUpper(s); }
inline std::string Utf8Lower(const std::string & s) { return fhutf8::ToLower(s); }
inline bool Utf8Valid(const std::string & s) { return fhutf8::Valid(s); }
inline std::string Utf8Fix(const std::string & s) { return fhutf8::Encode(fhutf8::Decode(s)); }
inline CScriptArray * Utf8Chars(const std::string & s)
{
    std::vector<char32_t> v = fhutf8::Decode(s);
    asIScriptContext * ctx = asGetActiveContext();
    CScriptArray * a = CScriptArray::Create(ctx->GetEngine()->GetTypeInfoByDecl("array<string>"),(asUINT)(v.size()));
    for(size_t i = 0; i < v.size(); i++) { std::string c; fhutf8::Append(c,v[i]); *(std::string *)(a->At((asUINT)(i))) = c; }
    return a;
}
inline CScriptArray * Utf8Codes(const std::string & s)
{
    std::vector<char32_t> v = fhutf8::Decode(s);
    asIScriptContext * ctx = asGetActiveContext();
    CScriptArray * a = CScriptArray::Create(ctx->GetEngine()->GetTypeInfoByDecl("array<int>"),(asUINT)(v.size()));
    for(size_t i = 0; i < v.size(); i++) *(int *)(a->At((asUINT)(i))) = (int)(v[i]);
    return a;
}
inline std::string Utf8FromCodes(const CScriptArray * codes)
{
    std::string s;
    for(asUINT i = 0; codes && i < codes->GetSize(); i++)
    {
        int c = *(const int *)(codes->At(i));
        fhutf8::Append(s,(c < 0 || c > 0x10FFFF || (c >= 0xD800 && c <= 0xDFFF))? 0xFFFD : (char32_t)(c));
    }
    return s;
}

} // namespace fhutf8s

inline void FHRegisterUnicodeScripting(const FHScriptReg & reg)
{
    using namespace fhutf8s;
    const char * c = "Text";
    reg("int Utf8Length(const string &in text)",FH_SCRIPT_PTR_FUNCTION(Utf8Length),c,"The number of characters of a text (length() counts bytes; letters outside English take 2 to 4 bytes).");
    reg("string Utf8Substr(const string &in text, int start, int count = -1)",FH_SCRIPT_PTR_FUNCTION(Utf8Substr),c,"Characters of a text from start (0 is the first; negative: from the end), count of them (-1: to the end).");
    reg("string Utf8Upper(const string &in text)",FH_SCRIPT_PTR_FUNCTION(Utf8Upper),c,"The text in upper case (Latin with accents, Greek, Cyrillic, Armenian).");
    reg("string Utf8Lower(const string &in text)",FH_SCRIPT_PTR_FUNCTION(Utf8Lower),c,"The text in lower case.");
    reg("bool Utf8Valid(const string &in text)",FH_SCRIPT_PTR_FUNCTION(Utf8Valid),c,"True when the text is valid UTF-8.");
    reg("string Utf8Fix(const string &in text)",FH_SCRIPT_PTR_FUNCTION(Utf8Fix),c,"The text with invalid bytes replaced by the replacement character.");
    reg("array<string>@ Utf8Chars(const string &in text)",FH_SCRIPT_PTR_FUNCTION(Utf8Chars),c,"The characters of a text.");
    reg("array<int>@ Utf8Codes(const string &in text)",FH_SCRIPT_PTR_FUNCTION(Utf8Codes),c,"The Unicode code points of a text.");
    reg("string Utf8FromCodes(const array<int> &in codes)",FH_SCRIPT_PTR_FUNCTION(Utf8FromCodes),c,"A text of Unicode code points.");
}

#endif // FHUNICODESCRIPT_H
