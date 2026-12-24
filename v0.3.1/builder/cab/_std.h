// Minimal standard-library subset for the code generated on the user's computer. Project code (GPL-3.0-or-later).
#ifndef TTNR_STD
#define TTNR_STD
typedef signed char int8_t;typedef short int16_t;typedef int int32_t;typedef long long int64_t;
typedef unsigned char uint8_t;typedef unsigned short uint16_t;typedef unsigned int uint32_t;typedef unsigned long long uint64_t;
typedef unsigned long long size_t;typedef long long ptrdiff_t;typedef long long intptr_t;typedef unsigned long long uintptr_t;
#define INT8_MIN (-128)
#define INT8_MAX 127
#define INT16_MIN (-32768)
#define INT16_MAX 32767
#define UINT8_MAX 255
#define UINT16_MAX 65535
#define INT_MAX 2147483647
#define INT_MIN (-2147483647-1)
#define INT32_MAX 2147483647
#define INT32_MIN (-2147483647-1)
#define UINT32_MAX 0xffffffffu
#define UINT64_MAX 0xffffffffffffffffull
extern "C" {
void *__cdecl memcpy(void *,const void *,size_t);void *__cdecl memmove(void *,const void *,size_t);void *__cdecl memset(void *,int,size_t);int __cdecl memcmp(const void *,const void *,size_t);
int __cdecl strcmp(const char *,const char *);size_t __cdecl strlen(const char *);
double __cdecl sqrt(double);double __cdecl sin(double);double __cdecl atan(double);double __cdecl atan2(double,double);double __cdecl exp(double);double __cdecl fabs(double);
__declspec(dllimport) float __cdecl sqrtf(float);__declspec(dllimport) float __cdecl sinf(float);__declspec(dllimport) float __cdecl atanf(float);__declspec(dllimport) float __cdecl atan2f(float,float);__declspec(dllimport) float __cdecl expf(float);
inline float __cdecl fabsf(float x){return (float)fabs(x);}
__declspec(dllimport) char *__cdecl getenv(const char *);__declspec(dllimport) __declspec(noreturn) void __cdecl abort(void);
struct _iobuf;typedef _iobuf FILE;__declspec(dllimport) FILE *__cdecl __acrt_iob_func(unsigned);__declspec(dllimport) int __cdecl fflush(FILE *);__declspec(dllimport) size_t __cdecl fwrite(const void *,size_t,size_t,FILE *);
int __cdecl fprintf(FILE *,const char *,...);
}
#define stderr (__acrt_iob_func(2))
namespace std {
using ::int8_t;using ::int16_t;using ::int32_t;using ::int64_t;using ::uint8_t;using ::uint16_t;using ::uint32_t;using ::uint64_t;using ::size_t;using ::ptrdiff_t;using ::uintptr_t;using ::intptr_t;
using ::memcpy;using ::memmove;using ::memset;using ::memcmp;using ::strcmp;using ::strlen;using ::getenv;using ::abort;using ::fprintf;using ::fflush;using ::FILE;
inline float sqrt(float x) noexcept {return ::sqrtf(x);}inline float sin(float x) noexcept {return ::sinf(x);}inline float atan(float x) noexcept {return ::atanf(x);}inline float atan2(float y,float x) noexcept {return ::atan2f(y,x);}inline float exp(float x) noexcept {return ::expf(x);}inline float fabs(float x) noexcept {return ::fabsf(x);}
using ::sqrt;using ::sin;using ::atan;using ::atan2;using ::exp;using ::fabs;
template<bool B,class T,class F> struct conditional{using type=T;};template<class T,class F> struct conditional<false,T,F>{using type=F;};template<bool B,class T,class F> using conditional_t=typename conditional<B,T,F>::type;
template<class T> struct remove_reference{using type=T;};template<class T> struct remove_reference<T&>{using type=T;};template<class T> struct remove_reference<T&&>{using type=T;};
template<class T> inline constexpr bool is_signed_v=T(-1)<T(0);
template<class T> [[nodiscard]] constexpr typename remove_reference<T>::type&& move(T&& t) noexcept {return static_cast<typename remove_reference<T>::type&&>(t);}
template<class T> constexpr void swap(T&a,T&b) noexcept {T t=std::move(a);a=std::move(b);b=std::move(t);}
template<class T> constexpr const T& max(const T&a,const T&b) noexcept {return a<b?b:a;}template<class T> constexpr const T& min(const T&a,const T&b) noexcept {return b<a?b:a;}
template<class To,class From> [[nodiscard]] constexpr To bit_cast(const From&v) noexcept {return __builtin_bit_cast(To,v);}
template<class T> [[nodiscard]] constexpr int countl_zero(T v) noexcept {if(v==0)return sizeof(T)*8;if constexpr(sizeof(T)==8)return __builtin_clzll(v);else return __builtin_clz((unsigned)v)-(32-(int)sizeof(T)*8);}
template<class T> struct numeric_limits{static constexpr bool s=T(-1)<T(0);static constexpr int d=sizeof(T)*8;
 static constexpr T (max)() noexcept {return s?T((1ull<<(d-1))-1):T(~0ull);}static constexpr T (min)() noexcept {return s?T(1ull<<(d-1)):T(0);}static constexpr T lowest() noexcept {return (min)();}};
}
#endif
