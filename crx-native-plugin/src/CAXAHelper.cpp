#include "StdAfx.h"
#include <afxdllx.h>

// CRX extension module instance. Keep this module bootstrap structure aligned
// with the official ObjectCRX HelloWorld sample.
AC_IMPLEMENT_EXTENSION_MODULE(CAXAHelperDLL)

#ifdef NEVER
AFX_EXTENSION_MODULE CAXAHelperExtDLL = { NULL, NULL };
#endif

extern "C" BOOL WINAPI DllMain(HINSTANCE hInstance, DWORD dwReason, LPVOID lpReserved)
{
    UNREFERENCED_PARAMETER(lpReserved);

    if (dwReason == DLL_PROCESS_ATTACH)
    {
        _hdllInstance = hInstance;
        CAXAHelperDLL.AttachInstance(hInstance);
    }
    else if (dwReason == DLL_PROCESS_DETACH)
    {
        CAXAHelperDLL.DetachInstance();
    }

    return TRUE;
}
