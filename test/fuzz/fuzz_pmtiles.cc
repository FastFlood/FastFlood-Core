// Fuzzing the reading of PMTiles archives (io/pmtiles.h): the directories (varints, run lengths, offsets) and their
// gzip, as a server or a file gives them. Nothing may crash or read outside the bytes.
#include <cstddef>
#include <cstdint>
#include <vector>
#include "io/pmtiles.h"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t * data, size_t size)
{
    (void)PMTiles::DeserializeDirectory(data, size);
    std::vector<uint8_t> out;
    if(PMTiles::Gunzip(data, size, out))
    {
        (void)PMTiles::DeserializeDirectory(out.data(), out.size());
    }
    if(size >= 8)
    {
        (void)PMTiles::ReadU64LE(data);
        size_t pos = 0;
        (void)PMTiles::ReadVarint(data, size, pos);
    }
    return 0;
}
