#pragma once
#include "PluginDescription.h"
#include "RegistryFile.h"
#include <charconv>
#include <cmath>

namespace opendaw::plugins
{
inline constexpr auto maxPreflightStateTextBytes=((model::maxPluginStateBytes+2)/3)*4;
inline constexpr auto maxPreflightRequestBytes=maxPreflightStateTextBytes+512*1024;

inline juce::String fileString(const std::filesystem::path& path)
{
    const auto bytes=path.u8string();
    return juce::String::fromUTF8(reinterpret_cast<const char*>(bytes.data()),static_cast<int>(bytes.size()));
}
inline bool writePreflightRequest(const std::filesystem::path& file,const model::PluginSlot& slot,
                                  double rate,const juce::String& nonce,const std::string& expectedClassId={})
{
    if(slot.state.size()>model::maxPluginStateBytes)return false;
    juce::XmlElement xml("OPENDAW_PREFLIGHT");xml.setAttribute("nonce",nonce);
    xml.setAttribute("expectedClassId",expectedClassId);xml.setAttribute("rate",rate);xml.setAttribute("inputs",slot.inputs);xml.setAttribute("outputs",slot.outputs);
    xml.addChildElement(nativeDescription(slot.description).createXml().release());
    if(!slot.state.empty())xml.createNewChildElement("STATE")->addTextElement(
        juce::MemoryBlock(slot.state.data(),slot.state.size()).toBase64Encoding());
    for(const auto& p:slot.parameters)
    {auto* e=xml.createNewChildElement("PARAM");e->setAttribute("id",p.id);e->setAttribute("value",p.value);}
    const auto request=xml.toString().toStdString();
    return request.size()<=maxPreflightRequestBytes && writeRegistry(file,request);
}
inline bool readPreflightRequest(const std::filesystem::path& file,const juce::String& nonce,
                                 model::PluginSlot& slot,double& rate,std::string* expectedClassId=nullptr)
{
    std::error_code ec;const auto size=std::filesystem::file_size(file,ec);
    if(ec || size>maxPreflightRequestBytes)return false;
    auto xml=juce::XmlDocument::parse(juce::File(fileString(file)));
    if(!xml || !xml->hasTagName("OPENDAW_PREFLIGHT") || xml->getStringAttribute("nonce")!=nonce)return false;
    if(expectedClassId)*expectedClassId=xml->getStringAttribute("expectedClassId").toStdString();
    auto* child=xml->getChildByName("PLUGIN");juce::PluginDescription desc;
    if(!child || !desc.loadFromXml(*child))return false;
    slot.description=description(desc);slot.instrument=desc.isInstrument;
    slot.inputs=xml->getIntAttribute("inputs",-1);slot.outputs=xml->getIntAttribute("outputs",-1);
    rate=xml->getDoubleAttribute("rate");
    if(!model::validPluginDescription(slot.description) || slot.inputs<0 || slot.inputs>2
        || slot.outputs<1 || slot.outputs>2 || !std::isfinite(rate) || rate<1 || rate>384000)return false;
    if(auto* state=xml->getChildByName("STATE"))
    {
        const auto text=state->getAllSubText();
        const std::string_view encoded(text.toRawUTF8(),text.getNumBytesAsUTF8());
        const auto dot=encoded.find('.');
        if(dot==std::string_view::npos)return false;
        std::size_t count{};
        const auto length=std::from_chars(encoded.data(),encoded.data()+dot,count);
        // JUCE's MemoryBlock decoder allocates the length declared in the
        // prefix before decoding. Check it against both the budget and input.
        if(length.ec!=std::errc{} || length.ptr!=encoded.data()+dot
            || count>model::maxPluginStateBytes || encoded.size()-dot-1!=(count*8+5)/6)return false;
        juce::MemoryBlock bytes;
        if(!bytes.fromBase64Encoding(text))return false;
        const auto* begin=static_cast<const std::uint8_t*>(bytes.getData());
        if(bytes.getSize())slot.state.assign(begin,begin+bytes.getSize());
    }
    for(auto* p:xml->getChildWithTagNameIterator("PARAM"))
    {
        if(slot.parameters.size()>=model::maxStoredPluginParameters)return false;
        const auto id=p->getStringAttribute("id").toStdString();const auto value=p->getDoubleAttribute("value",-1);
        if(!model::validName(id) || !std::isfinite(value) || value<0 || value>1)return false;
        model::PluginParameter parameter;parameter.id=id;parameter.value=value;slot.parameters.push_back(std::move(parameter));
    }
    return true;
}
}
