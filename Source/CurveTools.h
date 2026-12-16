#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

// Editor-side operations on normalized host parameters. No audio-thread state.
namespace CurveTools
{
constexpr int capacity=12;
enum class Action { mirror, soften, exaggerate, humanize, connectEnds, flattenSelected };
using Points=std::array<float,capacity>;

inline Points apply(Action action, const Points& source, int count, float neutral,
                    int selected, const Points& randomValues={}) noexcept
{
    Points result=source;
    count=std::clamp(count,2,capacity);
    neutral=std::clamp(neutral,0.0f,1.0f);
    selected=std::clamp(selected,0,count-1);
    for(int i=0;i<count;++i) {
        const auto index=std::size_t(i);
        float value=source[index];
        switch(action) {
            case Action::mirror: value=source[std::size_t(count-1-i)]; break;
            case Action::soften: value=neutral+0.5f*(value-neutral); break;
            case Action::exaggerate: value=neutral+1.5f*(value-neutral); break;
            case Action::humanize: value+=0.10f*(std::clamp(randomValues[index],0.0f,1.0f)-0.5f); break;
            case Action::connectEnds: value=source[0]+(source[std::size_t(count-1)]-source[0])*float(i)/float(count-1); break;
            case Action::flattenSelected: value=source[std::size_t(selected)]; break;
        }
        result[index]=std::clamp(value,0.0f,1.0f);
    }
    return result;
}
}
