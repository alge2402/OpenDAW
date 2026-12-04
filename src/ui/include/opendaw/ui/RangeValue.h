#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <cmath>
#include <optional>
#include <stdexcept>

namespace opendaw::ui
{
enum class RangeKind { invalid, constant, variable };

// Validate before constructing a JUCE range. A single value has no normalisation.
inline RangeKind classifyRange(double start,double end,double interval)
{
    if(!std::isfinite(start) || !std::isfinite(end) || !std::isfinite(interval)
       || end<start || interval<0 || !std::isfinite(end-start))return RangeKind::invalid;
    return end==start?RangeKind::constant:RangeKind::variable;
}
inline std::optional<juce::NormalisableRange<double>> makeVariableRange(double start,double end,double interval)
{
    if(classifyRange(start,end,interval)!=RangeKind::variable)return {};
    return juce::NormalisableRange<double>(start,end,interval);
}

// A numeric control that displays constants without fabricating a slider domain.
// Variable domains retain JUCE's continuous/discrete slider behaviour.
class RangeValue final : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit RangeValue(int textWidth=48):textWidth_(textWidth){addAndMakeVisible(text_);text_.setJustificationType(juce::Justification::centredLeft);}
    bool setRange(double start,double end,double interval)
    {
        const auto previous=kind_==RangeKind::invalid?start:getValue();
        kind_=classifyRange(start,end,interval);minimum_=start;maximum_=end;
        if(auto range=makeVariableRange(start,end,interval))
        {
            if(!slider_)slider_=std::make_unique<juce::Slider>();
            slider_->onValueChange=nullptr;
            slider_->setSliderStyle(juce::Slider::IncDecButtons);
            slider_->setTextBoxStyle(juce::Slider::TextBoxLeft,false,textWidth_,22);
            slider_->setNormalisableRange(*range);
            slider_->setTextValueSuffix(suffix_);
            slider_->setTooltip(getTooltip());
            slider_->setValue(previous,juce::dontSendNotification);
            slider_->onValueChange=[this]{if(onValueChange)onValueChange();};
            addAndMakeVisible(*slider_);
        }
        else slider_.reset();
        text_.setVisible(!slider_);
        text_.setText(kind_==RangeKind::constant?juce::String(start)+suffix_:juce::String::fromUTF8("Ungültiger Bereich"),juce::dontSendNotification);
        resized();return kind_!=RangeKind::invalid;
    }
    void setValue(double value,juce::NotificationType notification)
    {if(slider_ && std::isfinite(value))slider_->setValue(value,notification);}
    double getValue() const
    {
        if(kind_==RangeKind::invalid)throw std::logic_error("Numeric control has no valid range");
        return slider_?slider_->getValue():minimum_;
    }
    double getMaximum() const{return maximum_;}
    bool isConstant() const{return kind_==RangeKind::constant;}
    void setTextValueSuffix(const juce::String& suffix)
    {
        suffix_=suffix;if(slider_)slider_->setTextValueSuffix(suffix);
        else if(isConstant())text_.setText(juce::String(minimum_)+suffix,juce::dontSendNotification);
    }
    void setTooltip(const juce::String& tooltip) override
    {juce::SettableTooltipClient::setTooltip(tooltip);text_.setTooltip(tooltip);if(slider_)slider_->setTooltip(tooltip);}
    void resized() override{if(slider_)slider_->setBounds(getLocalBounds());text_.setBounds(getLocalBounds());}
    std::function<void()> onValueChange;
private:
    int textWidth_{48};
    RangeKind kind_{RangeKind::invalid};double minimum_{},maximum_{};juce::String suffix_;
    std::unique_ptr<juce::Slider> slider_;juce::Label text_;
};
}
