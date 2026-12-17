// Package entry point of deki-qr.
#include "DekiQrPackage.h"
#include "DekiQr.h"
#include <deki/interop/Plugin.h>
#include <deki/LogSystem.h>

extern void DekiQrRegisterComponents();
extern int DekiQrGetAutoComponentCount();
extern const Deki::ComponentMeta* DekiQrGetAutoComponentMeta(int index);

namespace DekiQr
{

static bool s_QrRegistered = false;

}  // namespace DekiQr
// The exports below are C symbols at global scope; the package's own
// registration helpers and statics live in its namespace.
using namespace DekiQr;

extern "C"
{
    DEKI_QR_API int DekiQrEnsureRegistered()
    {
#ifdef DEKI_EDITOR
        if (s_QrRegistered)
        {
            return ::DekiQrGetAutoComponentCount();
        }
        s_QrRegistered = true;
        ::DekiQrRegisterComponents();
        return ::DekiQrGetAutoComponentCount();
#else
        return 0;
#endif
    }

    DEKI_PLUGIN_API const char* DekiPluginGetName()
    {
        return "Deki QR Package";
    }
    DEKI_PLUGIN_API const char* DekiPluginGetVersion()
    {
#ifdef DEKI_PACKAGE_VERSION
        return DEKI_PACKAGE_VERSION;
#else
        return "0.0.0-dev";
#endif
    }

    DEKI_PLUGIN_API int DekiPluginInit()
    {
        return 0;
    }

    DEKI_PLUGIN_API void DekiPluginShutdown()
    {
        s_QrRegistered = false;
    }

#ifdef DEKI_EDITOR
    DEKI_PLUGIN_API int DekiPluginGetComponentCount()
    {
        return ::DekiQrGetAutoComponentCount();
    }
    DEKI_PLUGIN_API const Deki::ComponentMeta* DekiPluginGetComponentMeta(int index)
    {
        return ::DekiQrGetAutoComponentMeta(index);
    }
#else
    DEKI_PLUGIN_API int DekiPluginGetComponentCount()
    {
        return 0;
    }
    DEKI_PLUGIN_API const Deki::ComponentMeta* DekiPluginGetComponentMeta(int)
    {
        return nullptr;
    }
#endif

    DEKI_PLUGIN_API void DekiPluginRegisterComponents()
    {
#ifdef DEKI_EDITOR
        DekiQrEnsureRegistered();
#endif
    }

}  // extern "C"
