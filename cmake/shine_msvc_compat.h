/* Forced-include for building shine with MSVC: shine marks some variables with the GCC-only
   __attribute__((unused)); MSVC doesn't know the keyword, so make it expand to nothing. */
#pragma once
#if defined(_MSC_VER) && ! defined(__clang__)
 #define __attribute__(x)
#endif
