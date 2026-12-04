#pragma once
#include <opendaw/plugins/Vst3Host.h>
class AccessibilityLifetimeAudit;
bool runVst3IntegrationTests(opendaw::control::CommandService&,opendaw::engine::AudioEngine&,opendaw::plugins::Vst3Host&,const juce::StringArray&,AccessibilityLifetimeAudit* shutdownAudit=nullptr);
