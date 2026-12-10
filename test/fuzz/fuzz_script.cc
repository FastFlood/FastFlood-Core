// Fuzzing the compiler of scripts (scripting/: the preprocessor of FastHazard and AngelScript): any text, as typed in
// the console or opened from a file, may be refused but must not crash the program. Only compiled, never run.
#include <cstddef>
#include <cstdint>
#include <string>
#include "test/test_helpers.h"
#include "scripting/scriptmanager.h"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t * data, size_t size)
{
    static ScriptManager * sm = []()
    {
        FHTestInit();
        return new ScriptManager();
    }();
    if(size > 64 * 1024)
    {
        return 0;
    }
    std::string code(reinterpret_cast<const char *>(data), size);
    //(no #include of files: the fuzzer must not read the disk)
    if(code.find("#include") != std::string::npos)
    {
        return 0;
    }
    (void)sm->LoadAndCompileFromString(code, "", false, true, "", "fuzz", [](const asSMessageInfo *){});
    return 0;
}
