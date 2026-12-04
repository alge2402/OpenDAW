#pragma once
#include <opendaw/instruments/Sf2Writer.h>
#include <functional>
namespace opendaw::instruments
{
// Original RIFF/HYDRA data stays immutable. Edited exports patch only represented fields.
struct Sf2Archive
{
    std::vector<std::uint8_t> bytes;
    std::vector<Sf2Instrument> instruments;
    std::vector<Sf2Preset> presets;
    std::vector<model::ObjectId> sampleIds;
    std::vector<std::pair<model::ObjectId,std::size_t>> bags;
    std::vector<std::string> warnings;
};
using Sf2ImportProgress=std::function<void(unsigned)>;
Sf2Status importSf2(const std::filesystem::path&,Sf2Project&,std::stop_token={},Sf2ImportProgress={});
Sf2Status restoreSf2Archive(std::vector<std::uint8_t>,Sf2Project&,std::stop_token={});
Sf2Status validateSf2ArchiveEdits(const Sf2Project&);
Sf2Encoded encodeImportedSf2(const Sf2Project&,std::stop_token={});
}
