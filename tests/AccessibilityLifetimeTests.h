#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <memory>

// Holds real native Toggle and Value providers across component destruction.
// Windows implementation uses the pinned JUCE native declaration read-only.
class AccessibilityLifetimeAudit
{
public:
    AccessibilityLifetimeAudit();
    ~AccessibilityLifetimeAudit();
    void capture(juce::Component&);
    bool verifyDestroyed();
    int toggleCount() const;
    int valueCount() const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
