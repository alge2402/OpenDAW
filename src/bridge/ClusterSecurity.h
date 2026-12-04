#pragma once
#include <opendaw/bridge/ClusterNetwork.h>
#include <mbedtls/ctr_drbg.h>
#include <mbedtls/entropy.h>
#include <mbedtls/pk.h>
#include <mbedtls/x509_crt.h>
#include <mbedtls/ssl.h>
namespace opendaw::bridge::cluster::detail
{
struct Identity
{
    mbedtls_entropy_context entropy;mbedtls_ctr_drbg_context random;
    mbedtls_pk_context key;mbedtls_x509_crt certificate;
    juce::String pem,fingerprint;
    Identity();~Identity();
    void load(const std::filesystem::path&,const juce::String& id);
    juce::String nonce();
};
juce::String certificateFingerprint(const mbedtls_x509_crt&);
juce::String certificateId(const mbedtls_x509_crt&);
void requireTls(int rc,const char* operation);
void secureDirectory(const std::filesystem::path&);
void writePrivate(const std::filesystem::path&,const std::string&,bool protect=false);
std::string readPrivate(const std::filesystem::path&,bool protect=false,std::size_t limit=262144);
}
