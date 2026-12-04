#pragma once
#include <opendaw/instruments/Sf2Writer.h>
namespace opendaw::control
{
// .odsfproj embeds immutable 16-bit PCM; it is deliberately distinct from RIFF SF2.
instruments::Sf2Status readSoundFontProject(const std::filesystem::path&,instruments::Sf2Project&,std::stop_token={});
instruments::Sf2Status writeSoundFontProject(const std::filesystem::path&,const instruments::Sf2Project&,bool replace=false,std::stop_token={});
instruments::Sf2Status exportSoundFont(const std::filesystem::path&,const instruments::Sf2Project&,bool replace=false,std::stop_token={});
}
