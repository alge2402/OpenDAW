#include "ClusterSecurity.h"
#include <mbedtls/error.h>
#include <mbedtls/sha256.h>
#include <mbedtls/oid.h>
#include <fstream>
#include <iomanip>
#include <sstream>
#if JUCE_WINDOWS
#include <windows.h>
#include <wincrypt.h>
#include <sddl.h>
#include <aclapi.h>
#else
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#endif

namespace opendaw::bridge::cluster::detail
{
void requireTls(int rc,const char* operation)
{
    if(rc==0)return;char error[160]{};mbedtls_strerror(rc,error,sizeof(error));throw std::runtime_error(std::string(operation)+": "+error);
}
juce::String certificateFingerprint(const mbedtls_x509_crt& crt)
{
    unsigned char digest[32]{};requireTls(mbedtls_sha256(crt.raw.p,crt.raw.len,digest,0),"Certificate digest");
    return juce::String::toHexString(digest,32,0).toLowerCase();
}
juce::String certificateId(const mbedtls_x509_crt& crt)
{
    for(auto* n=&crt.subject;n;n=n->next)if(MBEDTLS_OID_CMP(MBEDTLS_OID_AT_CN,&n->oid)==0)return juce::String::fromUTF8(reinterpret_cast<const char*>(n->val.p),int(n->val.len));return {};
}
#if JUCE_WINDOWS
struct Security
{
    PSECURITY_DESCRIPTOR descriptor{};SECURITY_ATTRIBUTES attributes{sizeof(SECURITY_ATTRIBUTES),nullptr,FALSE};
    Security(){if(!ConvertStringSecurityDescriptorToSecurityDescriptorW(L"D:P(A;OICI;FA;;;SY)(A;OICI;FA;;;OW)",SDDL_REVISION_1,&descriptor,nullptr))throw std::runtime_error("Cannot create private cluster ACL");attributes.lpSecurityDescriptor=descriptor;}
    ~Security(){LocalFree(descriptor);}
};
#endif
void secureDirectory(const std::filesystem::path& directory)
{
    if(directory.empty()||!directory.is_absolute())throw std::runtime_error("Absolute cluster storage directory required");
   #if JUCE_WINDOWS
    Security security;
    if(!CreateDirectoryW(directory.c_str(),&security.attributes)&&GetLastError()!=ERROR_ALREADY_EXISTS)throw std::runtime_error("Cannot create private cluster directory");
    const auto attr=GetFileAttributesW(directory.c_str());if(attr==INVALID_FILE_ATTRIBUTES||!(attr&FILE_ATTRIBUTE_DIRECTORY)||(attr&FILE_ATTRIBUTE_REPARSE_POINT))throw std::runtime_error("Unsafe cluster directory");
    BOOL present{},defaulted{};PACL dacl{};GetSecurityDescriptorDacl(security.descriptor,&present,&dacl,&defaulted);
    if(SetNamedSecurityInfoW(const_cast<wchar_t*>(directory.c_str()),SE_FILE_OBJECT,DACL_SECURITY_INFORMATION|PROTECTED_DACL_SECURITY_INFORMATION,nullptr,nullptr,dacl,nullptr)!=ERROR_SUCCESS)throw std::runtime_error("Cannot restrict cluster directory ACL");
   #else
    if(::mkdir(directory.c_str(),0700)!=0&&errno!=EEXIST)throw std::runtime_error("Cannot create private cluster directory");
    struct stat info{};if(lstat(directory.c_str(),&info)!=0||!S_ISDIR(info.st_mode)||info.st_uid!=geteuid()||chmod(directory.c_str(),0700)!=0)throw std::runtime_error("Unsafe cluster directory permissions");
   #endif
}
void writePrivate(const std::filesystem::path& path,const std::string& bytes,bool protect)
{
    // Keep the exclusive sibling independent of the destination filename.
    // Portable Windows profiles can fit the target below MAX_PATH while the
    // former target-name + UUID staging suffix exceeded it during decode.
    const auto staged=path.parent_path()/(".tmp-"+juce::Uuid().toString().toStdString());std::string stored=bytes;
   #if JUCE_WINDOWS
    DATA_BLOB encrypted{};if(protect){DATA_BLOB input{DWORD(bytes.size()),reinterpret_cast<BYTE*>(const_cast<char*>(bytes.data()))};if(!CryptProtectData(&input,L"OpenDAW C1 identity",nullptr,nullptr,nullptr,CRYPTPROTECT_UI_FORBIDDEN,&encrypted))throw std::runtime_error("DPAPI key protection failed");stored.assign(reinterpret_cast<char*>(encrypted.pbData),encrypted.cbData);SecureZeroMemory(encrypted.pbData,encrypted.cbData);LocalFree(encrypted.pbData);}
    Security security;HANDLE file=CreateFileW(staged.c_str(),GENERIC_WRITE,0,&security.attributes,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(file==INVALID_HANDLE_VALUE)throw std::runtime_error("Cannot create private cluster file");DWORD written{};
    const bool ok=WriteFile(file,stored.data(),DWORD(stored.size()),&written,nullptr)&&written==stored.size()&&FlushFileBuffers(file);CloseHandle(file);
    if(!ok||!MoveFileExW(staged.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)){DeleteFileW(staged.c_str());throw std::runtime_error("Cannot commit private cluster file");}
   #else
    (void)protect;const int fd=::open(staged.c_str(),O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW,0600);if(fd<0)throw std::runtime_error("Cannot create private cluster file");
    std::size_t at=0;while(at<stored.size()){const auto n=::write(fd,stored.data()+at,stored.size()-at);if(n<=0){::close(fd);::unlink(staged.c_str());throw std::runtime_error("Cannot write private cluster file");}at+=std::size_t(n);}
    const bool ok=::fsync(fd)==0;::close(fd);if(!ok||::rename(staged.c_str(),path.c_str())!=0){::unlink(staged.c_str());throw std::runtime_error("Cannot commit private cluster file");}
   #endif
    if(protect){std::fill(stored.begin(),stored.end(),'\0');}
}
std::string readPrivate(const std::filesystem::path& path,bool protect,std::size_t limit)
{
   #if JUCE_WINDOWS
    const auto attr=GetFileAttributesW(path.c_str());if(attr==INVALID_FILE_ATTRIBUTES||(attr&FILE_ATTRIBUTE_REPARSE_POINT))throw std::runtime_error("Unsafe or missing cluster file");
   #else
    struct stat info{};if(lstat(path.c_str(),&info)!=0||!S_ISREG(info.st_mode)||info.st_uid!=geteuid()||(info.st_mode&077)!=0)throw std::runtime_error("Cluster file must be owned by this user and mode 0600");
   #endif
    const auto length=std::filesystem::file_size(path);if(length==0||length>limit)throw std::runtime_error("Cluster file size limit");
    std::ifstream input(path,std::ios::binary);std::string bytes(std::size_t(length),'\0');if(!input.read(bytes.data(),std::streamsize(length)))throw std::runtime_error("Cannot read cluster file");
   #if JUCE_WINDOWS
    if(protect){DATA_BLOB source{DWORD(bytes.size()),reinterpret_cast<BYTE*>(bytes.data())},clear{};if(!CryptUnprotectData(&source,nullptr,nullptr,nullptr,nullptr,CRYPTPROTECT_UI_FORBIDDEN,&clear))throw std::runtime_error("Cannot unlock this user's cluster key");bytes.assign(reinterpret_cast<char*>(clear.pbData),clear.cbData);SecureZeroMemory(clear.pbData,clear.cbData);LocalFree(clear.pbData);}
   #else
    (void)protect;
   #endif
    return bytes;
}
Identity::Identity()
{
    mbedtls_entropy_init(&entropy);mbedtls_ctr_drbg_init(&random);mbedtls_pk_init(&key);mbedtls_x509_crt_init(&certificate);
    constexpr unsigned char personalization[]="OpenDAW-C1-node-identity";
    requireTls(mbedtls_ctr_drbg_seed(&random,mbedtls_entropy_func,&entropy,personalization,sizeof(personalization)-1),"Secure entropy");
}
Identity::~Identity(){mbedtls_x509_crt_free(&certificate);mbedtls_pk_free(&key);mbedtls_ctr_drbg_free(&random);mbedtls_entropy_free(&entropy);}
juce::String Identity::nonce(){unsigned char bytes[32]{};requireTls(mbedtls_ctr_drbg_random(&random,bytes,sizeof(bytes)),"Session nonce");return juce::String::toHexString(bytes,sizeof(bytes),0);}
void Identity::load(const std::filesystem::path& directory,const juce::String& id)
{
    if(juce::Uuid(id).isNull())throw std::runtime_error("Persistent valid node UUID required");secureDirectory(directory);
    const auto certFile=directory/"identity.pem",keyFile=directory/"identity.key";
    if(std::filesystem::exists(certFile)||std::filesystem::exists(keyFile))
    {
        pem=juce::String::fromUTF8(readPrivate(certFile,false,8192).c_str());auto bytes=readPrivate(keyFile,true,8192);
        const auto rc=mbedtls_pk_parse_key(&key,reinterpret_cast<const unsigned char*>(bytes.c_str()),bytes.size()+1,nullptr,0,mbedtls_ctr_drbg_random,&random);std::fill(bytes.begin(),bytes.end(),'\0');requireTls(rc,"Load identity key");
    }
    else
    {
        requireTls(mbedtls_pk_setup(&key,mbedtls_pk_info_from_type(MBEDTLS_PK_ECKEY)),"Identity key setup");
        requireTls(mbedtls_ecp_gen_key(MBEDTLS_ECP_DP_SECP256R1,mbedtls_pk_ec(key),mbedtls_ctr_drbg_random,&random),"Identity key generation");
        mbedtls_x509write_cert crt;mbedtls_x509write_crt_init(&crt);mbedtls_mpi serial;mbedtls_mpi_init(&serial);
        struct Cleanup{mbedtls_x509write_cert* crt;mbedtls_mpi* serial;~Cleanup(){mbedtls_x509write_crt_free(crt);mbedtls_mpi_free(serial);}} cleanup{&crt,&serial};
        unsigned char serialBytes[16]{};requireTls(mbedtls_ctr_drbg_random(&random,serialBytes,sizeof(serialBytes)),"Certificate serial");serialBytes[0]&=0x7f;serialBytes[0]|=1;
        requireTls(mbedtls_mpi_read_binary(&serial,serialBytes,sizeof(serialBytes)),"Certificate serial encoding");
        mbedtls_x509write_crt_set_version(&crt,MBEDTLS_X509_CRT_VERSION_3);mbedtls_x509write_crt_set_md_alg(&crt,MBEDTLS_MD_SHA256);
        mbedtls_x509write_crt_set_subject_key(&crt,&key);mbedtls_x509write_crt_set_issuer_key(&crt,&key);
        const auto dn="CN="+id;requireTls(mbedtls_x509write_crt_set_subject_name(&crt,dn.toRawUTF8()),"Certificate identity");requireTls(mbedtls_x509write_crt_set_issuer_name(&crt,dn.toRawUTF8()),"Certificate issuer");
        requireTls(mbedtls_x509write_crt_set_serial(&crt,&serial),"Certificate serial");
        const auto now=juce::Time::getCurrentTime();const auto from=now-juce::RelativeTime::minutes(5),until=now+juce::RelativeTime::days(365);
        auto date=[](juce::Time t){return t.formatted("%Y%m%d%H%M%S");}; // UTC below, independent of local TZ
        auto utc=[](juce::Time t){const auto seconds=std::time_t(t.toMilliseconds()/1000);std::tm value{};
           #if JUCE_WINDOWS
            gmtime_s(&value,&seconds);
           #else
            gmtime_r(&seconds,&value);
           #endif
            char text[16]{};std::strftime(text,sizeof(text),"%Y%m%d%H%M%S",&value);return std::string(text);};
        (void)date;requireTls(mbedtls_x509write_crt_set_validity(&crt,utc(from).c_str(),utc(until).c_str()),"Certificate validity");
        requireTls(mbedtls_x509write_crt_set_basic_constraints(&crt,1,0),"Certificate constraints");
        requireTls(mbedtls_x509write_crt_set_key_usage(&crt,MBEDTLS_X509_KU_DIGITAL_SIGNATURE|MBEDTLS_X509_KU_KEY_CERT_SIGN),"Certificate usage");
        unsigned char certBuffer[4096]{},keyBuffer[4096]{};
        requireTls(mbedtls_x509write_crt_pem(&crt,certBuffer,sizeof(certBuffer),mbedtls_ctr_drbg_random,&random),"Write certificate");
        requireTls(mbedtls_pk_write_key_pem(&key,keyBuffer,sizeof(keyBuffer)),"Write identity key");pem=reinterpret_cast<const char*>(certBuffer);
        try{writePrivate(keyFile,reinterpret_cast<const char*>(keyBuffer),true);}catch(...){std::fill(std::begin(keyBuffer),std::end(keyBuffer),0);throw;}
        std::fill(std::begin(keyBuffer),std::end(keyBuffer),0);writePrivate(certFile,pem.toStdString());
    }
    requireTls(mbedtls_x509_crt_parse(&certificate,reinterpret_cast<const unsigned char*>(pem.toRawUTF8()),pem.getNumBytesAsUTF8()+1),"Load identity certificate");
    if(certificateId(certificate)!=id||certificate.next)throw std::runtime_error("Identity certificate does not match the persistent node UUID");
    requireTls(mbedtls_pk_check_pair(&certificate.pk,&key,mbedtls_ctr_drbg_random,&random),"Certificate/key match");
    fingerprint=certificateFingerprint(certificate);
}
}

namespace opendaw::bridge::cluster
{
Json publicCard(const juce::String& id,const juce::String& name,Role role,const juce::String& certificate)
{
    mbedtls_x509_crt crt;mbedtls_x509_crt_init(&crt);const auto rc=mbedtls_x509_crt_parse(&crt,reinterpret_cast<const unsigned char*>(certificate.toRawUTF8()),certificate.getNumBytesAsUTF8()+1);
    const auto hash=rc==0?detail::certificateFingerprint(crt):juce::String{};mbedtls_x509_crt_free(&crt);
    return object({{"format","OpenDAW-C1-Pairing-1"},{"protocolVersion",juce::String(wireMajor)+"."+juce::String(wireMinor)},{"nodeId",id},{"name",name},{"role",role==Role::controller?"controller":"worker"},{"certificate",certificate},{"sha256",hash}});
}
bool parseCard(const Json& card,Role expected,Peer& destination,juce::String& error)
{
    error="Invalid public pairing card";
    if(!card.isObject()||encode(card).getNumBytesAsUTF8()>12288||card["format"].toString()!="OpenDAW-C1-Pairing-1"||card["role"].toString()!=(expected==Role::controller?"controller":"worker"))return false;
    for(const auto* key:{"nodeId","name","certificate"})if(!card[key].isString())return false;
    if(card.hasProperty("sha256") && !card["sha256"].isString())return false;
    Peer peer;peer.id=card["nodeId"].toString();peer.name=card["name"].toString();peer.certificate=card["certificate"].toString();
    if(juce::Uuid(peer.id).isNull()||peer.name.isEmpty()||peer.name.getNumBytesAsUTF8()>256||peer.certificate.getNumBytesAsUTF8()>8192)return false;
    mbedtls_x509_crt crt;mbedtls_x509_crt_init(&crt);const auto rc=mbedtls_x509_crt_parse(&crt,reinterpret_cast<const unsigned char*>(peer.certificate.toRawUTF8()),peer.certificate.getNumBytesAsUTF8()+1);
    if(rc==0)peer.fingerprint=detail::certificateFingerprint(crt);
    const bool valid=rc==0&&!crt.next&&detail::certificateId(crt)==peer.id&&(!card.hasProperty("sha256") || card["sha256"].toString().toLowerCase()==peer.fingerprint)&&!mbedtls_x509_time_is_past(&crt.valid_to)&&!mbedtls_x509_time_is_future(&crt.valid_from)&&mbedtls_pk_can_do(&crt.pk,MBEDTLS_PK_ECDSA);
    mbedtls_x509_crt_free(&crt);if(!valid){error="Certificate UUID, validity or SHA-256 mismatch";return false;}destination=std::move(peer);error.clear();return true;
}
bool confirmPeer(const Json& card,Role expected,const juce::String& compared,const juce::String& address,Peer& peer,juce::String& error)
{
    if(!parseCard(card,expected,peer,error))return false;
    if(compared.removeCharacters(" :\r\n").toLowerCase()!=peer.fingerprint){error="Explicit independently compared SHA-256 fingerprint required";return false;}
    if(!privateIPv4(address)){error="Exact private LAN IPv4 address required";return false;}peer.address=address;return true;
}
Json configurationJson(const Configuration& c)
{
    auto peers=array(),subnets=array();for(const auto& s:c.allowedSubnets)subnets.append(s);
    for(const auto& p:c.peers)peers.append(object({{"id",p.id},{"name",p.name},{"address",p.address},{"certificate",p.certificate},{"fingerprint",p.fingerprint},{"enabled",p.enabled}}));
    return object({{"format",1},{"enabled",c.enabled},{"lanReviewed",c.lanReviewed},{"interface",c.interfaceName},{"bind",c.bindAddress},{"port",c.port},{"heartbeatMs",c.heartbeatMs},{"timeoutMs",c.timeoutMs},{"handshakeMs",c.handshakeMs},{"maxReconnects",c.maxReconnects},{"allowedSubnets",subnets},{"peers",peers}});
}
bool parseConfiguration(const Json& json,Configuration& destination)
{
    if(!json.isObject()||encode(json).getNumBytesAsUTF8()>262144||!json["format"].isInt()||int(json["format"])!=1)return false;
    Configuration c;
    for(auto* key:{"enabled","lanReviewed"})if(!json[key].isBool())return false;
    for(auto* key:{"interface","bind"})if(!json[key].isString()||json[key].toString().getNumBytesAsUTF8()>256)return false;
    for(auto* key:{"port","heartbeatMs","timeoutMs","handshakeMs","maxReconnects"})if(!json[key].isInt())return false;
    if(!json["allowedSubnets"].isArray()||json["allowedSubnets"].size()>int(maxNodes)||!json["peers"].isArray()||json["peers"].size()>int(maxNodes))return false;
    c.enabled=json["enabled"];c.lanReviewed=json["lanReviewed"];c.interfaceName=json["interface"].toString();c.bindAddress=json["bind"].toString();c.port=json["port"];c.heartbeatMs=json["heartbeatMs"];c.timeoutMs=json["timeoutMs"];c.handshakeMs=json["handshakeMs"];c.maxReconnects=json["maxReconnects"];
    for(const auto& s:*json["allowedSubnets"].getArray()){if(!s.isString()||s.toString().length()>32)return false;c.allowedSubnets.push_back(s.toString());}
    for(const auto& p:*json["peers"].getArray())
    {
        if(!p.isObject()||!p["enabled"].isBool())return false;
        for(auto* key:{"id","name","address","certificate","fingerprint"})if(!p[key].isString())return false;
        Peer peer;peer.id=p["id"].toString();peer.name=p["name"].toString();peer.address=p["address"].toString();peer.certificate=p["certificate"].toString();peer.fingerprint=p["fingerprint"].toString();peer.enabled=p["enabled"];
        if(peer.id.length()>64||peer.name.getNumBytesAsUTF8()>256||peer.address.length()>32||peer.certificate.getNumBytesAsUTF8()>8192||peer.fingerprint.length()!=64)return false;c.peers.push_back(std::move(peer));
    }
    if(validateConfiguration(c,Role::controller,{}).isNotEmpty()&&!c.enabled)return false;destination=std::move(c);return true;
}
}
