#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <filesystem>
#include <functional>
namespace opendaw::control {class CommandService;}
using ProjectRestoreWindowFactory=std::function<std::unique_ptr<juce::DocumentWindow>(opendaw::control::CommandService&,const std::filesystem::path&)>;
bool runProjectRestoreTests(const juce::StringArray&,const ProjectRestoreWindowFactory&);
