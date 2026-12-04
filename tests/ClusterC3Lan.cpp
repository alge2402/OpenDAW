#include "ClusterC3LanAcceptance.h"
int main(int argc,char** argv)
{
    if(argc!=2)return 2;
    return opendaw::c3acceptance::run(std::filesystem::absolute(std::filesystem::u8path(argv[1])),[]{});
}
