#pragma once
#include <opendaw/instruments/Sf2Writer.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <optional>
namespace opendaw::ui
{
class SoundFontKeyMap final:public juce::Component
{
public:
    std::function<void(model::ObjectId)> onSelect;
    std::function<void(const instruments::Sf2Zone&,std::uint64_t)> onCommit;
    void setZones(const std::vector<instruments::Sf2Zone>&,model::ObjectId,std::uint64_t,int octave,bool editable);
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    bool runGestureSmokeTest();
private:
    juce::Rectangle<float> plot() const;
    juce::Rectangle<float> zoneBounds(const instruments::Sf2Zone&) const;
    std::vector<instruments::Sf2Zone> zones_;
    model::ObjectId selected_{};std::uint64_t revision_{},gestureRevision_{};
    int octave_{4},handle_{};bool editable_{};
    juce::Point<float> down_;
    std::optional<instruments::Sf2Zone> draft_;
    instruments::Sf2Zone original_;
};
class SoundFontWaveform final:public juce::Component
{
public:
    std::function<void(const instruments::Sf2Zone&,std::uint64_t)> onCommit;
    void setZone(const instruments::Sf2Zone*,const instruments::Sf2Sample*,std::uint64_t,bool editable);
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    bool runGestureSmokeTest();
private:
    std::optional<instruments::Sf2Zone> zone_,draft_;
    std::shared_ptr<const instruments::Sf2Pcm> pcm_;
    std::array<std::array<float,2>,512> peaks_{};
    std::uint64_t revision_{},gestureRevision_{};int handle_{-1};bool editable_{};
    float x(std::uint64_t frame) const;
};
}
