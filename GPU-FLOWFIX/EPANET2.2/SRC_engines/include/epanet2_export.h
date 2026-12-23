
#ifndef DLLEXPORT_H
#define DLLEXPORT_H

#ifdef SHARED_EXPORTS_BUILT_AS_STATIC
#  define DLLEXPORT
#  define EPANET2_NO_EXPORT
#else
#  ifndef DLLEXPORT
#    ifdef epanet2_EXPORTS
        /* We are building this library */
#      define DLLEXPORT __declspec(dllexport)
#    else
        /* We are using this library */
#      define DLLEXPORT __declspec(dllimport)
#    endif
#  endif

#  ifndef EPANET2_NO_EXPORT
#    define EPANET2_NO_EXPORT 
#  endif
#endif

#ifndef EPANET2_DEPRECATED
#  define EPANET2_DEPRECATED __declspec(deprecated)
#endif

#ifndef EPANET2_DEPRECATED_EXPORT
#  define EPANET2_DEPRECATED_EXPORT DLLEXPORT EPANET2_DEPRECATED
#endif

#ifndef EPANET2_DEPRECATED_NO_EXPORT
#  define EPANET2_DEPRECATED_NO_EXPORT EPANET2_NO_EXPORT EPANET2_DEPRECATED
#endif

/* NOLINTNEXTLINE(readability-avoid-unconditional-preprocessor-if) */
#if 0 /* DEFINE_NO_DEPRECATED */
#  ifndef EPANET2_NO_DEPRECATED
#    define EPANET2_NO_DEPRECATED
#  endif
#endif

#endif /* DLLEXPORT_H */
