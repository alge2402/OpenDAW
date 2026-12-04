#include "ClusterAudioFields.h"
#include "ClusterAudioJson.h"
#include <string_view>
#include <typeinfo>
namespace opendaw::bridge::cluster::detail
{
namespace
{
struct JsonWriter
{
    juce::MemoryOutputStream bytes{1024};juce::JSON::FormatOptions format;
    explicit JsonWriter(int p):format(juce::JSON::FormatOptions{}.withSpacing(juce::JSON::Spacing::singleLine).withMaxDecimalPlaces(p)){}
    void quoted(const juce::String& text)
    {
        const auto* data=text.toRawUTF8();const auto size=text.getNumBytesAsUTF8();
        for(std::size_t i=0;i<size;++i)
            if(static_cast<unsigned char>(data[i])<32 || static_cast<unsigned char>(data[i])>=127 || data[i]=='"' || data[i]=='\\')
            {juce::JSON::writeToStream(bytes,Json(text),format);return;}
        bytes.writeByte('"');bytes.write(data,size);bytes.writeByte('"');
    }
    void write(const Json& value)
    {
        if(value.isString()){quoted(value.toString());return;}
        if(const auto* list=value.getArray())
        {
            bytes.writeByte('[');for(int i=0;i<list->size();++i){if(i)bytes.write(", ",2);write(list->getReference(i));}bytes.writeByte(']');return;
        }
        if(const auto* object=value.getDynamicObject();object && typeid(*object)==typeid(juce::DynamicObject))
        {
            const auto& fields=object->getProperties();bytes.writeByte('{');
            for(int i=0;i<fields.size();++i){if(i)bytes.write(", ",2);quoted(fields.getName(i).toString());bytes.write(": ",2);write(fields.getValueAt(i));}
            bytes.writeByte('}');return;
        }
        juce::JSON::writeToStream(bytes,value,format);
    }
};
}
juce::String encodeJson(const Json& value,int decimalPlaces)
{
    JsonWriter writer(decimalPlaces);writer.write(value);
    return writer.bytes.toUTF8();
}
bool pcmText(std::string_view value)
{
    if(value.size()!=5464)return false;
    const auto* current=value.data();const auto* end=current+5464;while(current!=end){const auto ch=*current++;if(!(ch>='A' && ch<='Z' || ch>='a' && ch<='z' || ch>='0' && ch<='9' || ch=='+' || ch=='/' || ch=='='))return false;}return true;
}
juce::String encodeTransport(const Json& value)
{
    return encodeJson(value);
}
bool decodeTransport(const char* bytes,std::size_t size,Json& value)
{
    if(size>maxMessageBytes)return false;
    const std::string_view data(bytes,size);const auto at=data.find("\"pcm\"");
    if(at!=std::string_view::npos && data.find("\"pcm\"",at+5)==std::string_view::npos)
    {
        auto start=at+5;while(start<size && (data[start]==' ' || data[start]=='\t'))++start;
        if(start<size && data[start++]==':')
        {
            while(start<size && (data[start]==' ' || data[start]=='\t'))++start;
            if(start<size && data[start++]== '"' && start+5464<size && data[start+5464]=='"' && pcmText(data.substr(start,5464)))
            {
                std::string metadata(bytes,start);metadata.append(bytes+start+5464,size-start-5464);Json header;
                if(metadata.find('\\')==std::string::npos && decode(juce::String::fromUTF8(metadata.data(),int(metadata.size())),header) && header[audioKeys::type].toString()=="c34-audio" && header[audioKeys::body][audioKeys::kind].toString()=="audio-block" && header[audioKeys::body][audioKeys::pcm].isString() && header[audioKeys::body][audioKeys::pcm].toString().isEmpty() && !header.hasProperty("pcm"))
                {header[audioKeys::body].getDynamicObject()->setProperty(audioKeys::pcm,juce::String::fromUTF8(bytes+start,5464));value=std::move(header);return true;}
            }
        }
    }
    return decode(juce::String::fromUTF8(bytes,int(size)),value);
}
}
