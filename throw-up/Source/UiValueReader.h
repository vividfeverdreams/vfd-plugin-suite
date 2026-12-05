#pragma once
#include <juce_core/juce_core.h>
#include <optional>
#include <cmath>
#include <cerrno>
#include <cstdlib>

namespace throwup::ui {
// UI only. Raw host units and stored choice strings never pass through this reader.
inline std::optional<double> readValue(const juce::String& input, const juce::String& unit)
{
    const auto text=input.trim().toLowerCase().toStdString();
    if(text.empty())return {};
    char* end=nullptr;
    errno=0;
    const double number=std::strtod(text.c_str(),&end);
    if(end==text.c_str()||errno==ERANGE||!std::isfinite(number))return {};
    auto suffix=juce::String::fromUTF8(end).trim();
    double multiplier=1;
    if(suffix.isNotEmpty()) {
        if(unit=="ms" && suffix=="s")multiplier=1000;
        else if(unit=="s" && suffix=="ms")multiplier=.001;
        else if(unit=="Hz" && suffix=="khz")multiplier=1000;
        else if(!suffix.equalsIgnoreCase(unit))return {};
    }
    const auto value=number*multiplier;
    return std::isfinite(value)?std::optional<double>(value):std::nullopt;
}
}
