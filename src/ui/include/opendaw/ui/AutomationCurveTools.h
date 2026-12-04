#pragma once
#include <opendaw/model/ProjectState.h>
#include <opendaw/ui/Theme.h>
#include <algorithm>
#include <cmath>
#include <functional>
#include <memory>

namespace opendaw::ui
{
struct AutomationSegmentSelection
{
    model::ObjectId first{},last{};
    int index(const std::vector<model::AutomationPoint>& points) const
    {for(std::size_t i=0;i+1<points.size();++i)if(points[i].id==first && points[i+1].id==last)return static_cast<int>(i);return -1;}
    void clear(){first=last=0;}
};
template<class Position>
juce::Path automationSegmentPath(const model::AutomationPoint& a,const model::AutomationPoint& b,Position position,juce::Rectangle<int> clip,bool discrete=false)
{
    juce::Path path;const auto from=position(a),to=position(b);if(to.x<=from.x || to.x<clip.getX()-6 || from.x>clip.getRight()+6)return path;
    const auto first=std::clamp((clip.getX()-6-from.x)/(to.x-from.x),0.0f,1.0f),last=std::clamp((clip.getRight()+6-from.x)/(to.x-from.x),0.0f,1.0f);
    const int steps=std::clamp(static_cast<int>(std::ceil((to.x-from.x)*(last-first))),1,8192);
    for(int i=0;i<=steps;++i)
    {
        const double t=first+(last-first)*double(i)/steps;
        const auto shape=discrete?(t>=1?1.0:0.0):model::automationShape(a.curveType,t,a.curveAmount);
        const juce::Point<float> p{float(from.x+(to.x-from.x)*t),float(from.y+(to.y-from.y)*shape)};
        if(i==0)path.startNewSubPath(p);else path.lineTo(p);
    }
    return path;
}
template<class Position>
void drawAutomationSegments(juce::Graphics& g,const std::vector<model::AutomationPoint>& points,Position position,juce::Rectangle<int> clip,
                            juce::Colour colour,const AutomationSegmentSelection& selected,bool discrete=false)
{
    for(std::size_t i=0;i+1<points.size();++i)
    {
        const auto& a=points[i];const auto& b=points[i+1];const bool active=a.id==selected.first&&b.id==selected.last;
        g.setColour(active?theme::text:colour);g.strokePath(automationSegmentPath(a,b,position,clip,discrete),juce::PathStrokeType(active?3.0f:1.7f));
    }
}
template<class Position>
AutomationSegmentSelection hitAutomationSegment(const std::vector<model::AutomationPoint>& points,Position position,juce::Rectangle<int> clip,juce::Point<float> mouse)
{
    if(!clip.contains(mouse.roundToInt()))return {};
    for(std::size_t i=0;i+1<points.size();++i)
    {juce::Path stroke;juce::PathStrokeType(12).createStrokedPath(stroke,automationSegmentPath(points[i],points[i+1],position,clip));if(stroke.contains(mouse))return {points[i].id,points[i+1].id};}
    return {};
}
class AutomationCurveToolbar final:public juce::Component
{
    class CurveButton final:public juce::Button
    {
    public:
        explicit CurveButton(unsigned n):Button(juce::String(model::automationShapeName(static_cast<model::AutomationCurveType>(n)))),type(static_cast<model::AutomationCurveType>(n))
        {setTooltip(getName());setComponentID("automation-curve-"+juce::String(n));setClickingTogglesState(false);}
        void paintButton(juce::Graphics& g,bool over,bool down) override
        {
            const auto area=getLocalBounds().toFloat().reduced(1);g.setColour(getToggleState()?theme::accent.withAlpha(.25f):over?theme::line:theme::background);g.fillRoundedRectangle(area,3);
            g.setColour((getToggleState()?theme::accent:theme::muted).withAlpha(isEnabled()?1.0f:.3f));g.drawRoundedRectangle(area,3,1);
            juce::Path path;const auto r=area.reduced(6,5);for(int i=0;i<=32;++i){const double t=i/32.0;const juce::Point<float> p{float(r.getX()+r.getWidth()*t),float(r.getBottom()-r.getHeight()*model::automationShape(type,t))};if(!i)path.startNewSubPath(p);else path.lineTo(p);}g.strokePath(path,juce::PathStrokeType(down?2.5f:1.6f));
        }
        model::AutomationCurveType type;
    };
    std::array<std::unique_ptr<CurveButton>,model::automationCurveTypeCount> buttons_;
public:
    std::function<void(model::AutomationCurveType)> onCurve;
    AutomationCurveToolbar()
    {
        for(unsigned i=0;i<buttons_.size();++i){auto& b=buttons_[i];b=std::make_unique<CurveButton>(i);addAndMakeVisible(*b);b->onClick=[this,i]{if(onCurve)onCurve(static_cast<model::AutomationCurveType>(i));};}select({});
    }
    void select(std::optional<model::AutomationCurveType> type)
    {for(auto& b:buttons_){b->setEnabled(type.has_value());b->setToggleState(type && b->type==*type,juce::dontSendNotification);}}
    void resized() override
    {auto row=getLocalBounds();const int width=row.getWidth()/int(buttons_.size());for(auto& b:buttons_)b->setBounds(row.removeFromLeft(width).reduced(1));}
    bool allDisabled() const{for(const auto& b:buttons_)if(b->isEnabled())return false;return true;}
};
}
