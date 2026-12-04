#pragma once
#include <opendaw/control/PluginCommands.h>
namespace opendaw::control
{
enum class AutomationDomain {channel,plugin,midiCC,midiPitchBend};
struct AutomationAddress
{
    AutomationDomain domain{AutomationDomain::channel};
    model::ObjectId channel{},slot{},clip{};
    model::AutomationTarget target{model::AutomationTarget::volume};
    std::string parameter;int midiChannel{1},controller{};
    bool operator==(const AutomationAddress&) const=default;
};
struct AutomationTargetInfo
{
    AutomationAddress address;std::string name,unit,parameterName;
    double minimum{},maximum{2},current{};std::optional<double> defaultValue;
    bool discrete{},automatable{true},metadataKnown{true},enabled{true},visible{};int steps{};std::string pluginClassId;
};
struct AutomationTargetResult {Result result;AutomationTargetInfo info;std::uint64_t revision{};};
struct AutomationPointEdit
{model::ObjectId id{};model::Tick tick{};double value{};std::optional<model::AutomationCurveType> curve;};
enum class AutomationEditStrategy {insert,update,replaceRange,remove};
struct AutomationPointsEdit
{
    AutomationAddress address;AutomationEditStrategy strategy{};std::vector<AutomationPointEdit> points;
    model::Tick first{},last{};bool enabled{true},visible{true};
};
inline constexpr std::size_t maxAutomationEditPoints=128;
Result applyAutomationPoints(model::ProjectState&,const AutomationPointsEdit&,PluginController*);
}
