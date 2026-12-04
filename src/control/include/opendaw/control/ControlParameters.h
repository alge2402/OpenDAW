#pragma once
#include <opendaw/engine/ControlPreview.h>
#include <opendaw/control/Result.h>
#include <string>
namespace opendaw::control
{
using ControlKind=engine::ControlKind;
struct ControlTarget
{
    ControlKind kind{};model::ObjectId object{};std::string parameter;
    bool operator==(const ControlTarget&) const=default;
};
enum class ControlGestureAction {update,commit,cancel};
struct ControlGesture {ControlGestureAction action{};ControlTarget target;double value{};};
struct ControlValue {Result result;double value{};int parameterIndex{-1};};
}
