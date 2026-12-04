#pragma once
#include <opendaw/bridge/ManagedMcpSettings.h>
#include <filesystem>
#include <memory>

namespace opendaw::ui
{
class ManagedMcp
{
public:
    using Settings = bridge::managedMcp::Settings;
    enum class Phase { disabled, starting, active, stopping, error };
    enum class Action { start, stop, apply, validateCertificate };
    struct Status
    {
        Settings settings;
        Phase phase = Phase::disabled;
        bool loaded{}, certificateCheck{}, hasToken{};
        juce::String error, expiry, tokenReference;
    };

    explicit ManagedMcp(const std::filesystem::path& preference, juce::String bridgeProof = {});
    ~ManagedMcp();
    Status status() const;
    juce::String token() const;
    void request(Action, Settings, juce::String tokenEdit = {}, juce::String bridgeEpoch = {});
    void prepareShutdown();
    static juce::String generateToken();
    static juce::File executable();
    static juce::String openCode(const Settings&, bool stdio, bool version1 = false, bool httpClientKey = false);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
