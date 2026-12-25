#include <opendaw/model/ProjectState.h>
#include <algorithm>
#include <cmath>
namespace opendaw::model
{
bool validAutomationShape(AutomationCurveType type,double amount) noexcept
{return static_cast<unsigned>(type)<automationCurveTypeCount && amount==1;}
const char* automationShapeName(AutomationCurveType type) noexcept
{
    constexpr const char* names[]{"Linear","Ease In","Ease Out","S-Kurve","Exponential","Logarithmisch"};
    const auto n=static_cast<unsigned>(type);return n<automationCurveTypeCount?names[n]:"Invalid";
}
double automationShape(AutomationCurveType type,double t,double amount) noexcept
{
    if(!std::isfinite(t))return 0;
    if(t<=0)return 0;if(t>=1)return 1;
    if(!validAutomationShape(type,amount))return t;
    constexpr double exp4minus1=53.598150033144239;
    switch(type)
    {
        case AutomationCurveType::linear:return t;
        case AutomationCurveType::easeIn:return t*t;
        case AutomationCurveType::easeOut:return t*(2-t);
        case AutomationCurveType::sCurve:return t*t*(3-2*t);
        case AutomationCurveType::exponential:return std::expm1(4*t)/exp4minus1;
        case AutomationCurveType::logarithmic:return std::log1p(exp4minus1*t)*.25;
    }
    return t;
}
AutomationPoint automationPointForInsert(const std::vector<AutomationPoint>& points,ObjectId id,Tick tick,double value)
{
    AutomationPoint result{id,tick,value};const auto next=std::lower_bound(points.begin(),points.end(),tick,[](const auto& p,Tick t){return p.tick<t;});
    if(next!=points.begin() && next!=points.end()){const auto& left=*(next-1);result.curveType=left.curveType;result.curveAmount=left.curveAmount;}
    return result;
}
bool validAutomationValue(AutomationTarget p,double v) noexcept
{
    if(!std::isfinite(v))return false;
    switch(p){case AutomationTarget::volume:return v>=0 && v<=2;case AutomationTarget::pan:return v>=-1 && v<=1;case AutomationTarget::mute:return v==0 || v==1;}return false;
}
double automationValue(const AutomationCurve& c,AutomationTarget p,double tick,double base) noexcept
{
    if(!c.enabled || c.points.empty() || !std::isfinite(tick))return base;
    // Sample-rate lookups use the immutable point storage directly, including
    // in Debug builds where constructing checked STL iterators can lock.
    const auto* first=c.points.data();
    const auto* end=first+c.points.size();
    const auto* it=std::upper_bound(first,end,tick,[](double t,const auto& a){return t<a.tick;});
    if(it==first)return p==AutomationTarget::mute && tick<it->tick?base:it->value;
    const auto& a=*(it-1);if(it==end || p==AutomationTarget::mute)return a.value;
    if(it->tick<=a.tick)return a.value;
    const auto u=automationShape(a.curveType,(tick-a.tick)/(it->tick-a.tick),a.curveAmount);
    return std::clamp(a.value+(it->value-a.value)*u,std::min(a.value,it->value),std::max(a.value,it->value));
}
}
