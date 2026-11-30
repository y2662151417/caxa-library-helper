#pragma once

#pragma pack(push, 8)
#pragma warning(disable: 4786 4996)

#define STRICT
#ifndef VC_EXTRALEAN
#define VC_EXTRALEAN
#endif

#ifndef WINVER
#define WINVER 0x0A00
#endif
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif

#include <map>
#include <cstdlib>
#include <afxwin.h>
#include <afxext.h>

#ifndef _AFX_NO_OLE_SUPPORT
#include <afxole.h>
#include <afxodlgs.h>
#include <afxdisp.h>
#endif
#ifndef _AFX_NO_DB_SUPPORT
#include <afxdb.h>
#endif
#ifndef _AFX_NO_DAO_SUPPORT
#include <afxdao.h>
#endif
#include <afxdtctl.h>
#ifndef _AFX_NO_AFXCMN_SUPPORT
#include <afxcmn.h>
#endif

// CAXA ObjectCRX SDK libraries
#pragma comment(lib, "Crx.lib")
#pragma comment(lib, "CrxDb.lib")
#pragma comment(lib, "CrxEdApi.lib")
#pragma comment(lib, "CrxGe.lib")
#pragma comment(lib, "CrxGi.lib")

#include "crxDefine.h"
#include "rxdict.h"
#include "crxcmd.h"
#include "crxEntryPoint.h"
#include "crxExtensionModule.h"

#pragma pack(pop)
