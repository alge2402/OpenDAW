#pragma once
#include <charconv>
#include <locale>
#include <sstream>
#include <string_view>
namespace opendaw::model
{
// Some Apple libc++ SDKs expose integral from_chars but no floating overload.
// Match its full-consumption, locale-independent, no-leading-whitespace contract.
template<class T>bool parseNumber(std::string_view text,T& value)
{
    if(text.empty()||text.front()=='+'||text.find_first_of(" \t\r\n\v\f")!=std::string_view::npos)return false;
    const auto magnitude=text.front()=='-'?text.substr(1):text;
    // libc++ streams accept hexadecimal floating input even in the classic
    // locale; decimal from_chars deliberately leaves its x/X suffix unread.
    if(magnitude.starts_with("0x")||magnitude.starts_with("0X"))return false;
    T parsed{};
    if constexpr(requires{std::from_chars(text.data(),text.data()+text.size(),parsed);})
    {
        const auto result=std::from_chars(text.data(),text.data()+text.size(),parsed);
        if(result.ec!=std::errc{}||result.ptr!=text.data()+text.size())return false;
    }
    else
    {
        std::istringstream stream{std::string(text)};stream.imbue(std::locale::classic());stream>>std::noskipws>>parsed;
        if(!stream||stream.peek()!=std::char_traits<char>::eof())return false;
    }
    value=parsed;return true;
}
}
