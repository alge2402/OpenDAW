#pragma once
#include <cstdlib>
#include <new>
#include <algorithm>
#ifdef _WIN32
#include <malloc.h>
#endif
thread_local bool fontRealtime=false;
thread_local std::size_t fontAllocations=0,fontFrees=0;
void* operator new(std::size_t n){if(fontRealtime)++fontAllocations;if(auto* p=std::malloc(std::max(n,std::size_t{1})))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void* p) noexcept{if(fontRealtime && p)++fontFrees;std::free(p);}
void operator delete[](void* p) noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t) noexcept{::operator delete(p);}
void operator delete[](void* p,std::size_t) noexcept{::operator delete(p);}
void* operator new(std::size_t n,std::align_val_t alignment)
{
    if(fontRealtime)++fontAllocations;const auto a=static_cast<std::size_t>(alignment);
#ifdef _WIN32
    auto* p=_aligned_malloc(std::max(n,std::size_t{1}),a);
#else
    auto* p=std::aligned_alloc(a,((std::max(n,std::size_t{1})+a-1)/a)*a);
#endif
    if(p)return p;throw std::bad_alloc();
}
void* operator new[](std::size_t n,std::align_val_t a){return ::operator new(n,a);}
void operator delete(void* p,std::align_val_t) noexcept
{
    if(fontRealtime && p)++fontFrees;
#ifdef _WIN32
    _aligned_free(p);
#else
    std::free(p);
#endif
}
void operator delete[](void* p,std::align_val_t a) noexcept{::operator delete(p,a);}
void operator delete(void* p,std::size_t,std::align_val_t a) noexcept{::operator delete(p,a);}
void operator delete[](void* p,std::size_t,std::align_val_t a) noexcept{::operator delete(p,a);}
