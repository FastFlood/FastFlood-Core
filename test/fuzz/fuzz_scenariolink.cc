// Fuzzing the links to scenarios and what the share service gives (common/registry/scenariolink.h, simhistory.h
// EntryFromShare): both come from elsewhere (a browser, the clipboard, the command line, the network). Nothing may
// crash, and a parsed id may only have the characters an id has.
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>
#include "common/registry/scenariolink.h"
#include "common/registry/simhistory.h"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t * data, size_t size)
{
    std::string text(reinterpret_cast<const char *>(data), size);
    fhlink::Parsed p = fhlink::Parse(text);
    if(p.kind == fhlink::Parsed::Kind::ShareId && !fhlink::ValidId(p.id))
    {
        std::abort();
    }
    (void)fhlink::IsLink(text);
    (void)fhlink::PercentDecode(text);
    (void)fhlink::QueryValue(text, "modelid");
    //(the answer of the share service, or the scenario in a link)
    nlohmann::json raw = nlohmann::json::parse(text, nullptr, false);
    if(!raw.is_discarded())
    {
        SharedSimEntry e;
        std::string err;
        if(SimulationHistoryManager::EntryFromShare(raw, p, e, err))
        {
            (void)SimulationHistoryManager::DescribeScenario(e);
        }
    }
    return 0;
}
