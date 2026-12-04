#include <opendaw/model/ProjectState.h>
#include <cmath>
#include <iomanip>
#include <sstream>
#include <limits>
namespace opendaw::model
{
bool validTimecodeRate(int fps) noexcept{return fps==24 || fps==25 || fps==30;}
std::string timecodeFromSeconds(double seconds,int fps)
{
    if(!validTimecodeRate(fps) || !std::isfinite(seconds) || seconds<0
       || seconds>double(std::numeric_limits<std::int64_t>::max()/fps)-1)return "--:--:--:--";
    // Frame containing this position, with tolerance for floating integration noise.
    const auto frames=static_cast<std::int64_t>(std::floor(seconds*fps+1e-7));
    const auto whole=frames/fps;
    std::ostringstream text;text<<std::setfill('0')<<std::setw(2)<<whole/3600<<':'
        <<std::setw(2)<<(whole/60)%60<<':'<<std::setw(2)<<whole%60<<':'<<std::setw(2)<<frames%fps;
    return text.str();
}
}
