#pragma once
#include <opendaw/control/Result.h>
#include <filesystem>
#include <vector>
#include <string>
#include <stop_token>
namespace opendaw::control::presetfiles
{
bool safeEntry(const std::filesystem::path&);
std::string newId();
std::string utcNow();
Result atomicFile(const std::filesystem::path&,const std::vector<std::uint8_t>&,bool replace,std::stop_token);
}
