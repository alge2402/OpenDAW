#include <opendaw/bridge/ClusterNetwork.h>
#include <charconv>
#include <fstream>
#include <sstream>
#if JUCE_WINDOWS
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#else
#include <ifaddrs.h>
#include <net/if.h>
#include <arpa/inet.h>
#if JUCE_LINUX
#include <linux/rtnetlink.h>
#include <sys/socket.h>
#include <unistd.h>
#endif
#if JUCE_MAC
#include <sys/sysctl.h>
#include <net/route.h>
#endif
#endif

namespace opendaw::bridge::cluster
{
namespace
{
bool ipv4(const juce::String& s,std::uint32_t& out) noexcept
{
    const auto text=s.toStdString();std::uint32_t n{};std::size_t at{};
    for(int part=0;part<4;++part){const auto end=text.find('.',at);const auto last=end==std::string::npos?text.size():end;
        if(last==at || last-at>3 || (last-at>1 && text[at]=='0'))return false;
        unsigned v{};const auto r=std::from_chars(text.data()+at,text.data()+last,v);
        if(r.ec!=std::errc{} || r.ptr!=text.data()+last || v>255 || ((part<3)!=(end!=std::string::npos)))return false;
        n=(n<<8)|v;at=last+1;
    }out=n;return true;
}
bool cidr(const juce::String& s,std::uint32_t& net,unsigned& prefix) noexcept
{
    const auto str=s.toStdString();const auto slash=str.find('/');
    if(slash==std::string::npos || !ipv4(juce::String(str.substr(0,slash)),net))return false;
    const auto r=std::from_chars(str.data()+slash+1,str.data()+str.size(),prefix);
    return r.ec==std::errc{} && r.ptr==str.data()+str.size() && prefix>=8 && prefix<=32;
}
std::uint32_t mask(unsigned prefix){return prefix?0xffffffffu<<(32-prefix):0;}
unsigned prefixOf(std::uint32_t bits)
{
    bits=ntohl(bits);unsigned n{};while(bits&0x80000000u){++n;bits<<=1;}return bits==0?n:0;
}
}
bool privateIPv4(const juce::String& s) noexcept
{
   #if defined(OPENDAW_CLUSTER_LOOPBACK_TEST)
    if(s=="127.0.0.1"||s=="127.0.0.2"||s=="127.0.0.3")return true;
   #endif
    std::uint32_t n{};return ipv4(s,n) && ((n>>24)==10 || (n>>20)==0xac1 || (n>>16)==0xc0a8) && (n&255)!=0 && (n&255)!=255;
}
bool inSubnet(const juce::String& address,const juce::String& subnet) noexcept
{
    std::uint32_t ip{},net{};unsigned prefix{};return ipv4(address,ip)&&cidr(subnet,net,prefix)&&(ip&mask(prefix))==(net&mask(prefix));
}
std::vector<LanInterface> lanInterfaces()
{
   #if defined(OPENDAW_CLUSTER_LOOPBACK_TEST)
    std::vector<LanInterface> fixtures{{"loopback-fixture","127.0.0.1",24},{"loopback-fixture","127.0.0.2",24},{"loopback-fixture","127.0.0.3",24}};
   #if JUCE_MAC
    // Darwin has only one preconfigured loopback source address. A second
    // local test worker binds an already configured physical address; no
    // aliases/routes are installed. This branch is absent from shipping code.
    ifaddrs* fixtureAddresses{};if(getifaddrs(&fixtureAddresses)==0)
    {
        for(auto* a=fixtureAddresses;a;a=a->ifa_next)if(a->ifa_addr&&a->ifa_addr->sa_family==AF_INET&&juce::String(a->ifa_name).startsWith("en"))
        {char ip[INET_ADDRSTRLEN]{};inet_ntop(AF_INET,&reinterpret_cast<sockaddr_in*>(a->ifa_addr)->sin_addr,ip,sizeof(ip));if(privateIPv4(ip))fixtures.push_back({"loopback-fixture",ip,24});}
        freeifaddrs(fixtureAddresses);
    }
   #endif
    return fixtures;
   #endif
    std::vector<LanInterface> result;
   #if JUCE_WINDOWS
    ULONG size=32768;std::vector<unsigned char> data(size);auto* adapters=reinterpret_cast<IP_ADAPTER_ADDRESSES*>(data.data());
    auto rc=GetAdaptersAddresses(AF_INET,GAA_FLAG_SKIP_ANYCAST|GAA_FLAG_SKIP_MULTICAST|GAA_FLAG_SKIP_DNS_SERVER,nullptr,adapters,&size);
    if(rc==ERROR_BUFFER_OVERFLOW && size<1024*1024){data.resize(size);adapters=reinterpret_cast<IP_ADAPTER_ADDRESSES*>(data.data());rc=GetAdaptersAddresses(AF_INET,0,nullptr,adapters,&size);}
    if(rc!=NO_ERROR)return result;
    for(auto* a=adapters;a;a=a->Next)
    {
        if(a->OperStatus!=IfOperStatusUp || (a->IfType!=IF_TYPE_ETHERNET_CSMACD && a->IfType!=IF_TYPE_IEEE80211))continue;
        MIB_IF_ROW2 row{};row.InterfaceLuid=a->Luid;if(GetIfEntry2(&row)!=NO_ERROR || !row.InterfaceAndOperStatusFlags.HardwareInterface)continue;
        for(auto* u=a->FirstUnicastAddress;u;u=u->Next)if(u->Address.lpSockaddr->sa_family==AF_INET)
        {char ip[INET_ADDRSTRLEN]{};inet_ntop(AF_INET,&reinterpret_cast<sockaddr_in*>(u->Address.lpSockaddr)->sin_addr,ip,sizeof(ip));
            if(privateIPv4(ip)&&u->OnLinkPrefixLength>=8&&u->OnLinkPrefixLength<=30)result.push_back({juce::String(a->AdapterName),ip,u->OnLinkPrefixLength});}
    }
   #else
    ifaddrs* addresses{};if(getifaddrs(&addresses)!=0)return result;
    for(auto* a=addresses;a;a=a->ifa_next)
    {
        if(!a->ifa_addr || !a->ifa_netmask || a->ifa_addr->sa_family!=AF_INET || !(a->ifa_flags&IFF_UP) || (a->ifa_flags&(IFF_LOOPBACK|IFF_POINTOPOINT)))continue;
       #if JUCE_LINUX
        if(!std::filesystem::exists(std::filesystem::path("/sys/class/net")/a->ifa_name/"device"))continue;
       #elif JUCE_MAC
        if(!juce::String(a->ifa_name).startsWith("en"))continue;
       #endif
        char ip[INET_ADDRSTRLEN]{};inet_ntop(AF_INET,&reinterpret_cast<sockaddr_in*>(a->ifa_addr)->sin_addr,ip,sizeof(ip));
        const auto prefix=prefixOf(reinterpret_cast<sockaddr_in*>(a->ifa_netmask)->sin_addr.s_addr);
        if(privateIPv4(ip)&&prefix>=8&&prefix<=30)result.push_back({a->ifa_name,ip,prefix});
    }freeifaddrs(addresses);
   #endif
    if(result.size()>64)result.resize(64);return result;
}
bool directLanRoute(const LanInterface& selected,const juce::String& peer)
{
   #if defined(OPENDAW_CLUSTER_LOOPBACK_TEST)
    if(selected.name=="loopback-fixture")
    {
       #if JUCE_MAC
        const auto interfaces=lanInterfaces();return peer.startsWith("127.0.0.")||std::any_of(interfaces.begin(),interfaces.end(),[&](const auto& i){return i.address==peer;});
       #else
        return selected.address!=peer&&peer.startsWith("127.0.0.");
       #endif
    }
   #endif
    if(!privateIPv4(peer)||peer==selected.address||!inSubnet(peer,selected.address+"/"+juce::String(selected.prefix)))return false;
   #if JUCE_WINDOWS
    NET_LUID luid{};if(ConvertInterfaceNameToLuidA(selected.name.toRawUTF8(),&luid)!=NO_ERROR)
    {
        ULONG size=32768;std::vector<unsigned char> data(size);auto* a=reinterpret_cast<IP_ADAPTER_ADDRESSES*>(data.data());
        if(GetAdaptersAddresses(AF_INET,0,nullptr,a,&size)!=NO_ERROR)return false;
        bool found=false;for(;a;a=a->Next)if(selected.name==a->AdapterName){luid=a->Luid;found=true;break;}if(!found)return false;
    }
    SOCKADDR_INET source{},destination{},bestSource{};source.Ipv4.sin_family=AF_INET;destination.Ipv4.sin_family=AF_INET;
    inet_pton(AF_INET,selected.address.toRawUTF8(),&source.Ipv4.sin_addr);inet_pton(AF_INET,peer.toRawUTF8(),&destination.Ipv4.sin_addr);
    MIB_IPFORWARD_ROW2 route{};
    return GetBestRoute2(nullptr,0,&source,&destination,0,&route,&bestSource)==NO_ERROR && route.InterfaceLuid.Value==luid.Value && route.NextHop.Ipv4.sin_addr.s_addr==0;
   #elif JUCE_LINUX
    // Ask the kernel for the actual route with this source address. Reading
    // only /proc/net/route would miss policy routing/VPN tables.
    const int fd=::socket(AF_NETLINK,SOCK_RAW|SOCK_CLOEXEC,NETLINK_ROUTE);if(fd<0)return false;
    struct Close{int fd;~Close(){::close(fd);}} close{fd};
    sockaddr_nl local{};local.nl_family=AF_NETLINK;if(::bind(fd,reinterpret_cast<sockaddr*>(&local),sizeof(local))!=0)return false;
    timeval timeout{0,100000};if(setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&timeout,sizeof(timeout))!=0)return false;
    struct Query{nlmsghdr header;rtmsg route;unsigned char attributes[64];} query{};
    query.header.nlmsg_len=NLMSG_LENGTH(sizeof(rtmsg));query.header.nlmsg_type=RTM_GETROUTE;query.header.nlmsg_flags=NLM_F_REQUEST;query.header.nlmsg_seq=1;
    query.route.rtm_family=AF_INET;query.route.rtm_dst_len=32;query.route.rtm_src_len=32;
    auto attribute=[&](int type,const juce::String& ip){in_addr address{};if(inet_pton(AF_INET,ip.toRawUTF8(),&address)!=1)return false;auto* attr=reinterpret_cast<rtattr*>(reinterpret_cast<char*>(&query)+NLMSG_ALIGN(query.header.nlmsg_len));attr->rta_type=static_cast<unsigned short>(type);attr->rta_len=RTA_LENGTH(sizeof(address));std::memcpy(RTA_DATA(attr),&address,sizeof(address));query.header.nlmsg_len=NLMSG_ALIGN(query.header.nlmsg_len)+RTA_ALIGN(attr->rta_len);return true;};
    if(!attribute(RTA_DST,peer)||!attribute(RTA_SRC,selected.address))return false;
    sockaddr_nl kernel{};kernel.nl_family=AF_NETLINK;if(sendto(fd,&query,query.header.nlmsg_len,0,reinterpret_cast<sockaddr*>(&kernel),sizeof(kernel))<0)return false;
    alignas(nlmsghdr) unsigned char buffer[8192]{};sockaddr_nl sender{};socklen_t senderSize=sizeof(sender);const auto received=recvfrom(fd,buffer,sizeof(buffer),0,reinterpret_cast<sockaddr*>(&sender),&senderSize);
    if(received<=0||sender.nl_pid!=0)return false;int remaining=int(received);
    for(auto* header=reinterpret_cast<nlmsghdr*>(buffer);NLMSG_OK(header,remaining);header=NLMSG_NEXT(header,remaining))
    {
        if(header->nlmsg_type!=RTM_NEWROUTE||header->nlmsg_seq!=1||header->nlmsg_len<NLMSG_LENGTH(sizeof(rtmsg)))continue;
        const auto* route=reinterpret_cast<const rtmsg*>(NLMSG_DATA(header));if(route->rtm_type!=RTN_UNICAST)return false;
        unsigned index{};bool gateway=false;int bytes=RTM_PAYLOAD(header);
        for(auto* attr=RTM_RTA(route);RTA_OK(attr,bytes);attr=RTA_NEXT(attr,bytes))
        {
            if(attr->rta_type==RTA_OIF&&RTA_PAYLOAD(attr)==sizeof(index))std::memcpy(&index,RTA_DATA(attr),sizeof(index));
            if(attr->rta_type==RTA_GATEWAY||attr->rta_type==RTA_VIA||attr->rta_type==RTA_MULTIPATH)gateway=true;
        }
        return !gateway&&index==if_nametoindex(selected.name.toRawUTF8());
    }return false;
   #elif JUCE_MAC
    int mib[]={CTL_NET,PF_ROUTE,0,AF_INET,NET_RT_DUMP,0};std::size_t size{};
    if(sysctl(mib,6,nullptr,&size,nullptr,0)!=0||size>4*1024*1024)return false;
    std::vector<char> data(size);if(sysctl(mib,6,data.data(),&size,nullptr,0)!=0)return false;
    std::uint32_t address{};ipv4(peer,address);int best=-1;bool direct=false;
    for(std::size_t offset=0;offset+sizeof(rt_msghdr)<=size;)
    {
        const auto* msg=reinterpret_cast<const rt_msghdr*>(data.data()+offset);
        if(msg->rtm_msglen<sizeof(rt_msghdr)||offset+msg->rtm_msglen>size)return false;
        const char* cursor=reinterpret_cast<const char*>(msg+1);const char* end=data.data()+offset+msg->rtm_msglen;
        std::uint32_t destination{},bits{};bool hasDestination=false,hasMask=false;
        for(int i=0;i<RTAX_MAX;++i)if(msg->rtm_addrs&(1<<i))
        {
            if(cursor+2>end)return false;const auto* sa=reinterpret_cast<const sockaddr*>(cursor);
            // Darwin routing messages use 32-bit sockaddr alignment even on
            // x86_64. sizeof(long) would misread a zero-length default mask.
            constexpr std::size_t alignment=sizeof(std::uint32_t);
            const auto length=sa->sa_len?((sa->sa_len+alignment-1)&~(alignment-1)):alignment;
            if(cursor+length>end)return false;
            if(i==RTAX_DST && sa->sa_family==AF_INET && sa->sa_len>=sizeof(sockaddr_in)){destination=ntohl(reinterpret_cast<const sockaddr_in*>(sa)->sin_addr.s_addr);hasDestination=true;}
            if(i==RTAX_NETMASK){alignas(sockaddr_in) unsigned char bytes[sizeof(sockaddr_in)]{};std::memcpy(bytes,cursor,std::min<std::size_t>(sa->sa_len,sizeof(bytes)));bits=ntohl(reinterpret_cast<const sockaddr_in*>(bytes)->sin_addr.s_addr);hasMask=true;}
            cursor+=length;
        }
        if((msg->rtm_flags&RTF_HOST)&&hasDestination){bits=0xffffffff;hasMask=true;}
        if(hasDestination&&hasMask&&(address&bits)==(destination&bits))
        {int prefix=0;auto b=bits;while(b&0x80000000){++prefix;b<<=1;}if(prefix>best){best=prefix;direct=msg->rtm_index==if_nametoindex(selected.name.toRawUTF8())&&!(msg->rtm_flags&RTF_GATEWAY)&&!(msg->rtm_flags&RTF_REJECT);}}
        offset+=msg->rtm_msglen;
    }return direct;
   #else
    return false;
   #endif
}
juce::String validateConfiguration(const Configuration& c,Role role,const std::vector<LanInterface>& interfaces)
{
    if(c.port<1024||c.port>65535||(c.port>=47501&&c.port<=47503))return "Invalid or reserved C1 port";
    if(c.heartbeatMs<100||c.heartbeatMs>30000||c.timeoutMs<c.heartbeatMs*3||c.timeoutMs>120000||c.handshakeMs<500||c.handshakeMs>30000||c.maxReconnects<0||c.maxReconnects>10)return "Invalid heartbeat, timeout or reconnect budget";
    if(c.peers.size()>maxNodes||c.allowedSubnets.size()>maxNodes)return "Node/subnet limit exceeded";
    for(const auto& subnet:c.allowedSubnets){std::uint32_t net{};unsigned prefix{};if(!cidr(subnet,net,prefix)||!privateIPv4(juce::String((net>>24)&255)+"."+juce::String((net>>16)&255)+"."+juce::String((net>>8)&255)+".1"))return "Only explicit private LAN CIDRs are allowed";}
    std::vector<juce::String> ids,addresses,fingerprints;
    for(const auto& p:c.peers)
    {
        if(p.id.isEmpty()||p.name.isEmpty()||p.name.getNumBytesAsUTF8()>256||p.fingerprint.length()!=64||p.certificate.getNumBytesAsUTF8()>8192)return "Invalid trusted peer record";
        if(std::find(ids.begin(),ids.end(),p.id)!=ids.end()||std::find(addresses.begin(),addresses.end(),p.address)!=addresses.end()||std::find(fingerprints.begin(),fingerprints.end(),p.fingerprint)!=fingerprints.end())return "Duplicate peer identity, address or certificate";
        ids.push_back(p.id);addresses.push_back(p.address);fingerprints.push_back(p.fingerprint);
        if(!privateIPv4(p.address))return "Exact private peer IPv4 address required";
    }
    if(!c.enabled)return {};
    if(!c.lanReviewed)return "Review selected interface, direct LAN routes and scoped firewall rules locally";
    const auto selected=std::find_if(interfaces.begin(),interfaces.end(),[&](const auto& i){return i.name==c.interfaceName&&i.address==c.bindAddress;});
    if(selected==interfaces.end())return "Select an active physical LAN interface and its exact IPv4 address";
    if(c.allowedSubnets.empty())return "An explicit peer IP/subnet allowlist is required";
    if(role==Role::worker&&c.peers.size()!=1)return "Worker requires exactly one explicitly trusted controller";
    // Peer eligibility is independent of global validity. A registered but
    // blocked peer cannot disable a master or an unrelated authenticated peer.
    return {};
}
juce::String peerAccessError(const Configuration& c,const Peer& p,const std::vector<LanInterface>& interfaces)
{
    if(!privateIPv4(p.address))return "Exact private peer IPv4 address required";
    const auto selected=std::find_if(interfaces.begin(),interfaces.end(),[&](const auto& i){return i.name==c.interfaceName&&i.address==c.bindAddress;});
    if(selected==interfaces.end())return "Selected physical LAN interface is unavailable";
    if(!std::any_of(c.allowedSubnets.begin(),c.allowedSubnets.end(),[&](const auto& subnet){return inSubnet(p.address,subnet);}))return "Peer is outside the explicit allowlist";
    bool sameLocal=p.address==c.bindAddress;
   #if defined(OPENDAW_CLUSTER_LOOPBACK_TEST) && JUCE_MAC
    if(c.interfaceName=="loopback-fixture")sameLocal=false;
   #endif
    if(sameLocal||!directLanRoute(*selected,p.address))return "Peer route is not direct on the selected physical LAN interface";
    return {};
}
}
