#include <opendaw/plugins/ParameterResources.h>
#include "ParameterRangeTests.h"
#include <opendaw/ui/RangeValue.h>
#include <opendaw/plugins/ParameterDomain.h>
#include <iostream>
#include <array>
#include <limits>
#include "HostedParameterFixture.h"
#include <opendaw/plugins/StereoPairBuffer.h>

bool runParameterRangeTests()
{
    using namespace opendaw::ui;
    try
    {
        auto check=[](bool ok,const char* text){if(!ok)throw std::runtime_error(text);};
        parameter_fixture::run(check);
        opendaw::plugins::StereoPairBuffer pair;int pairCalls=0;
        for(int i=0;i<10;++i)
        {
            check(pair.offset()==i%2,"MIDI offset follows pending frame");float l=static_cast<float>(i+1),r=-l;
            pair.process(l,r,[&](auto& block){++pairCalls;for(auto& channel:block)for(auto& sample:channel)sample*=2;});
            check(l==(i<2?0:2.0f*(i-1)) && r==-l,"Pair adapter exact stereo ordering and two-frame latency");
        }
        check(pairCalls==5,"Pair adapter invokes plugin once per two frames");
        auto continuous=makeVariableRange(-20,20,0);
        check(continuous && continuous->start==-20 && continuous->end==20 && continuous->interval==0,"continuous bounds unchanged");
        check(continuous->convertFrom0to1(.25)==-10 && continuous->convertTo0to1(10)==.75,"continuous normalisation");
        auto discrete=makeVariableRange(0,1,.5);
        check(discrete && discrete->snapToLegalValue(.7)==.5 && discrete->snapToLegalValue(1)==1,"discrete steps and endpoint");
        auto boolean=makeVariableRange(0,1,1);
        check(boolean && boolean->snapToLegalValue(.2)==0 && boolean->snapToLegalValue(.8)==1,"boolean domain");
        const auto nan=std::numeric_limits<double>::quiet_NaN(),inf=std::numeric_limits<double>::infinity();
        for(const auto steps:{2,3,std::numeric_limits<int>::max()})
            check(opendaw::plugins::validHostedParameterDomain(steps,0,1),"valid JUCE-hosted continuous/discrete metadata");
        for(const auto steps:{std::numeric_limits<int>::min(),-1,0,1})
            check(!opendaw::plugins::validHostedParameterDomain(steps,.5,.5),"invalid hosted step metadata rejected without remapping");
        for(const auto invalid:{nan,inf,-inf,-.01,1.01})
        {
            check(!opendaw::plugins::validHostedParameterDomain(2,invalid,.5),"invalid hosted current value rejected");
            check(!opendaw::plugins::validHostedParameterDomain(2,.5,invalid),"invalid hosted default value rejected");
        }
        for(const auto value:{-7.0,0.0,1.0,42.0})
            check(classifyRange(value,value,0)==RangeKind::constant && !makeVariableRange(value,value,0),"constant has no normalisable range");
        for(const auto bounds:{std::array<double,3>{1,0,0},{nan,1,0},{0,nan,0},{-inf,1,0},{0,inf,0},{0,1,-1},{0,1,nan},{0,1,inf},{-std::numeric_limits<double>::max(),std::numeric_limits<double>::max(),0}})
            check(classifyRange(bounds[0],bounds[1],bounds[2])==RangeKind::invalid && !makeVariableRange(bounds[0],bounds[1],bounds[2]),"malformed bounds rejected before construction");
        RangeValue value;int notifications=0;value.onValueChange=[&]{++notifications;};
        check(value.setRange(1,1,1) && value.isConstant() && value.getValue()==1,"original 1..1 page case");
        value.setValue(2,juce::sendNotificationSync);
        check(value.getValue()==1 && notifications==0,"constant cannot emit a fictitious value");
        check(value.setRange(1,4,1) && !value.isConstant(),"constant to discrete");
        value.setValue(2.2,juce::sendNotificationSync);
        check(value.getValue()==2 && notifications==1,"discrete rounding and notification");
        check(value.setRange(1,1,1) && value.isConstant() && value.getValue()==1 && notifications==1,"shrink to constant without edit notification");
        check(!value.setRange(2,1,1),"invalid control has no range");
        bool rejected=false;try{(void)value.getValue();}catch(const std::logic_error&){rejected=true;}
        check(rejected,"invalid control cannot supply an invented value");
        check(value.setRange(0,1,0) && value.getValue()==0,"recovery from invalid range");
        check(value.setRange(1,2'000'000,1),"large discrete page domain");
        value.setValue(2'000'000,juce::dontSendNotification);
        check(value.getValue()==2'000'000,"large page domain preserves its true endpoint");
        check(opendaw::plugins::parameterResourcesAllowed(4145),"valid large NI parameter tables fit memory budget");
        check(!opendaw::plugins::parameterResourcesAllowed(opendaw::plugins::maxNativePluginParameters+1),"native resource guard");
        {
            std::vector<std::unique_ptr<opendaw::plugins::ParameterReservation>> reservations;
            for(int i=0;i<5;++i)reservations.push_back(std::make_unique<opendaw::plugins::ParameterReservation>(100000));
            bool exhausted=false;try{opendaw::plugins::ParameterReservation over(100000);}catch(const std::runtime_error&){exhausted=true;}
            check(exhausted,"aggregate parameter memory is bounded");
        }
        {opendaw::plugins::ParameterReservation recovered(100000);}
        opendaw::plugins::StereoBlockBuffer block;int calls=0;
        for(int frame=0;frame<160;++frame)
        {
            check(block.offset()==frame%32,"block MIDI sample offset");float left=static_cast<float>(frame+1),right=-left;
            block.process(left,right,[&](auto& input){++calls;for(auto& channel:input)for(auto& value:channel)value*=2;});
            check(left==(frame<32?0:2.0f*(frame-31)) && right==-left,"exact 32-frame delay and signal continuity");
        }
        check(calls==5,"bounded block processing quantum");
        std::cout<<"PASS continuous / discrete / boolean / constant / malformed parameter ranges and page transitions\n";
        return true;
    }
    catch(const std::exception& e){std::cerr<<"Parameter ranges: "<<e.what()<<'\n';return false;}
}
