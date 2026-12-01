#include "StdAfx.h"

#include <stdio.h>
#include "crxutcds.h"
#include "crxedcds.h"
#include "cdscodes.h"
#include "crxdocman.h"
#include "dbapserv.h"
#include "dbmain.h"
#include "dbsymtb.h"
#include "crxutmem.h"
#include "rxclass.h"

// -----------------------------------------------------------------------------
// CAHELP: list the commands currently provided by this development build.
// -----------------------------------------------------------------------------
static void CmdCAHelp()
{
    crxutPrintf(_T("\n========== CAXA 助手 =========="));
    crxutPrintf(_T("\nCAHELP      - 显示助手命令说明"));
    crxutPrintf(_T("\nCAINFO      - 读取当前图纸名称和完整路径"));
    crxutPrintf(_T("\nCALAYERS    - 读取当前图纸的图层名称和颜色索引"));
    crxutPrintf(_T("\nCAENTITIES  - 只读统计模型空间实体属性"));
    crxutPrintf(_T("\nCASELECT    - 只读检查人工选中的实体属性"));
    crxutPrintf(_T("\nCASETBYLAYER- 按源颜色索引筛选选中对象并设置随层属性"));
    crxutPrintf(_T("\n注意：CASETBYLAYER 会修改当前图纸内存数据，需二次确认，不自动保存。"));
    crxutPrintf(_T("\n=============================="));
}

// -----------------------------------------------------------------------------
// CAINFO: read the active drawing title and full file path.
// API pattern is taken from the official ObjectCRX Chapter11 document sample.
// -----------------------------------------------------------------------------
static void CmdCAInfo()
{
    CRxApDocument* pDoc = (crxDocManager != NULL)
        ? crxDocManager->mdiActiveDocument()
        : NULL;

    if (pDoc == NULL)
    {
        crxutPrintf(_T("\n[CAXA 助手] 当前没有活动图纸。"));
        return;
    }

    const CxCHAR* pTitle = pDoc->docTitle();
    const CxCHAR* pFileName = pDoc->fileName();

    crxutPrintf(_T("\n========== 当前图纸信息 =========="));
    crxutPrintf(_T("\n图纸标题：%s"), (pTitle != NULL && pTitle[0] != 0) ? pTitle : _T("(未命名)"));
    crxutPrintf(_T("\n文件路径：%s"), (pFileName != NULL && pFileName[0] != 0) ? pFileName : _T("(尚未保存)"));
    crxutPrintf(_T("\n=================================="));
}

// -----------------------------------------------------------------------------
// CALAYERS diagnostics. Log each native API boundary so a host-side crash can
// be localized from %TEMP%\\CAXAHelper_CALAYERS.log without relying on the
// command line remaining visible.
// -----------------------------------------------------------------------------
static void CALayersWriteLog(const char* message)
{
    char path[MAX_PATH] = { 0 };
    const DWORD pathLength = GetTempPathA(MAX_PATH, path);
    if (pathLength == 0 || pathLength >= MAX_PATH)
    {
        strcpy_s(path, "C:\\CAXAHelper_CALAYERS.log");
    }
    else
    {
        strcat_s(path, "CAXAHelper_CALAYERS.log");
    }

    HANDLE hFile = CreateFileA(
        path,
        FILE_APPEND_DATA,
        FILE_SHARE_READ | FILE_SHARE_WRITE,
        NULL,
        OPEN_ALWAYS,
        FILE_ATTRIBUTE_NORMAL,
        NULL);
    if (hFile == INVALID_HANDLE_VALUE)
    {
        return;
    }

    DWORD bytesWritten = 0;
    WriteFile(hFile, message, static_cast<DWORD>(lstrlenA(message)),
        &bytesWritten, NULL);
    const char newline[] = "\r\n";
    WriteFile(hFile, newline, 2, &bytesWritten, NULL);
    FlushFileBuffers(hFile);
    CloseHandle(hFile);
}

static void CALayersWriteStatus(const char* stage, int status)
{
    char line[192] = { 0 };
    sprintf_s(line, sizeof(line), "%s: %d", stage, status);
    CALayersWriteLog(line);
}

static void CALayersShowError(LPCTSTR errorText)
{
    CString message;
    message.Format(_T("%s\n\n诊断日志：\n%%TEMP%%\\CAXAHelper_CALAYERS.log"),
        errorText);
    ::MessageBox(NULL, (LPCTSTR)message,
        _T("CAXA 助手 - CALAYERS 诊断"), MB_OK | MB_ICONWARNING);
}

// -----------------------------------------------------------------------------
// CALAYERS: read layer names and color indexes from the active drawing.
// The database/table/iterator sequence follows the official ObjectCRX
// Chapter04_SymbolTable/OperateLayer sample. Names are copied into CString
// before releasing the SDK-allocated buffer with free().
// -----------------------------------------------------------------------------
static void CmdCALayers()
{
    DeleteFileA(([]() -> LPCSTR {
        static char path[MAX_PATH] = { 0 };
        const DWORD n = GetTempPathA(MAX_PATH, path);
        if (n == 0 || n >= MAX_PATH)
        {
            strcpy_s(path, "C:\\CAXAHelper_CALAYERS.log");
        }
        else
        {
            strcat_s(path, "CAXAHelper_CALAYERS.log");
        }
        return path;
    })());

    CALayersWriteLog("----- CALAYERS started -----");

    CRxDbHostApplicationServices* pServices = crxdbHostApplicationServices();
    CALayersWriteLog(pServices != NULL
        ? "Stage 1: host application services acquired"
        : "Failure: host application services is NULL");
    if (pServices == NULL)
    {
        CALayersShowError(_T("失败：无法取得数据库服务。"));
        return;
    }

    CRxDbDatabase* pDatabase = pServices->workingDatabase();
    CALayersWriteLog(pDatabase != NULL
        ? "Stage 2: working database acquired"
        : "Failure: working database is NULL");
    if (pDatabase == NULL)
    {
        CALayersShowError(_T("失败：当前没有可用数据库。"));
        return;
    }

    CRxDbLayerTable* pLayerTable = NULL;
    CDraft::ErrorStatus status =
        pDatabase->getLayerTable(pLayerTable, CRxDb::kForRead);
    CALayersWriteStatus("getLayerTable status", static_cast<int>(status));
    if (status != CDraft::eOk || pLayerTable == NULL)
    {
        if (pLayerTable != NULL)
        {
            pLayerTable->close();
        }
        CALayersShowError(_T("失败：无法读取当前图纸的图层表。"));
        return;
    }

    CRxDbLayerTableIterator* pIter = NULL;
    status = pLayerTable->newIterator(pIter);
    CALayersWriteStatus("newIterator status", static_cast<int>(status));
    if (status != CDraft::eOk || pIter == NULL)
    {
        if (pIter != NULL)
        {
            delete pIter;
        }
        pLayerTable->close();
        CALayersShowError(_T("失败：无法创建图层遍历器。"));
        return;
    }

    int layerCount = 0;
    int unreadableCount = 0;
    const int maxDisplayedLayers = 30;
    CString layerDetails;

    while (!pIter->done())
    {
        char stage[96] = { 0 };
        sprintf_s(stage, sizeof(stage), "Layer %d: before getRecord", layerCount + unreadableCount + 1);
        CALayersWriteLog(stage);

        CRxDbLayerTableRecord* pRecord = NULL;
        status = pIter->getRecord(pRecord, CRxDb::kForRead);
        CALayersWriteStatus("iterator getRecord status", static_cast<int>(status));
        if (status != CDraft::eOk || pRecord == NULL)
        {
            if (pRecord != NULL)
            {
                pRecord->close();
            }
            ++unreadableCount;
            pIter->step();
            continue;
        }

        CxCHAR* pLayerName = NULL;
        CALayersWriteLog("Before layer record getName");
        const CDraft::ErrorStatus nameStatus = pRecord->getName(pLayerName);
        CALayersWriteStatus("layer record getName status", static_cast<int>(nameStatus));

        // Diagnostic isolation: copy the SDK-returned name into a fixed stack
        // buffer first, release it before constructing/allocating any CString.
        // This separates CString heap activity from the SDK buffer release.
        CxCHAR layerNameBuffer[1024] = { 0 };
        const bool hasLayerName =
            nameStatus == CDraft::eOk && pLayerName != NULL && pLayerName[0] != 0;
        if (hasLayerName)
        {
            wcsncpy_s(layerNameBuffer, _countof(layerNameBuffer), pLayerName, _TRUNCATE);
        }
        CALayersWriteLog("Layer name copied to stack buffer");

        if (pLayerName != NULL)
        {
            CALayersWriteLog("Before free(layer name; stack-copy diagnostic)");
            free(pLayerName);
            pLayerName = NULL;
            CALayersWriteLog("After free(layer name; stack-copy diagnostic)");
        }

        CString layerName = hasLayerName
            ? CString(layerNameBuffer)
            : CString(_T("(无法读取名称)"));

        CALayersWriteLog("Before layer color().colorIndex()");
        const int colorIndex = pRecord->color().colorIndex();
        CALayersWriteLog("After layer color().colorIndex()");

        ++layerCount;
        if (layerCount <= maxDisplayedLayers)
        {
            CString line;
            line.Format(_T("%d. 图层：%s    颜色索引：%d\n"),
                layerCount, (LPCTSTR)layerName, colorIndex);
            layerDetails += line;
        }

        CALayersWriteLog("Before layer record close");
        pRecord->close();
        CALayersWriteLog("After layer record close");

        pIter->step();
    }

    CALayersWriteLog("Before iterator delete");
    delete pIter;
    CALayersWriteLog("After iterator delete");

    CALayersWriteLog("Before layer table close");
    pLayerTable->close();
    CALayersWriteLog("After layer table close");

    CALayersWriteStatus("Final layer count", layerCount);
    CALayersWriteStatus("Final unreadable record count", unreadableCount);

    if (layerDetails.IsEmpty())
    {
        layerDetails = _T("(没有读取到图层记录。)");
    }

    CString resultText;
    resultText.Format(
        _T("图层读取完成。\n图层记录总数：%d\n读取失败记录数：%d"
           "\n\n图层名称与颜色索引（最多显示前30项）：\n%s"
           "\n\n本命令仅读取图层信息，没有修改图纸。"
           "\n\n诊断日志：\n%%TEMP%%\\CAXAHelper_CALAYERS.log"),
        layerCount, unreadableCount, (LPCTSTR)layerDetails);

    ::MessageBox(NULL, (LPCTSTR)resultText,
        _T("CAXA 助手 - CALAYERS 诊断"), MB_OK | MB_ICONINFORMATION);
}

// -----------------------------------------------------------------------------
// Shared diagnostics and entity-property readers.
// The layer/linetype records are opened directly by ObjectId, following the
// official ObjectCRX OperateLayer sample (crxdbOpenObject + getName).
// -----------------------------------------------------------------------------
static CString CAEntitiesLogPath()
{
    TCHAR tempPath[MAX_PATH] = { 0 };
    const DWORD pathLength = GetTempPath(MAX_PATH, tempPath);
    if (pathLength == 0 || pathLength >= MAX_PATH)
    {
        return CString(_T("C:\\CAXAHelper_CAENTITIES.log"));
    }

    CString path(tempPath);
    path += _T("CAXAHelper_CAENTITIES.log");
    return path;
}

static void CAEntitiesWriteLog(const char* message)
{
    const CString path = CAEntitiesLogPath();
    HANDLE hFile = CreateFile(
        path,
        FILE_APPEND_DATA,
        FILE_SHARE_READ | FILE_SHARE_WRITE,
        NULL,
        OPEN_ALWAYS,
        FILE_ATTRIBUTE_NORMAL,
        NULL);

    if (hFile == INVALID_HANDLE_VALUE)
    {
        return;
    }

    DWORD bytesWritten = 0;
    WriteFile(hFile, message, static_cast<DWORD>(lstrlenA(message)),
        &bytesWritten, NULL);
    const char newline[] = "\r\n";
    WriteFile(hFile, newline, 2, &bytesWritten, NULL);
    FlushFileBuffers(hFile);
    CloseHandle(hFile);
}

static void CAEntitiesWriteStatus(const char* stage, int status)
{
    char line[160] = { 0 };
    sprintf_s(line, sizeof(line), "%s: %d", stage, status);
    CAEntitiesWriteLog(line);
}

static void CAEntitiesShowMessage(const CxCHAR* resultText, LPCTSTR title)
{
    CString message;
    message.Format(_T("%s\n\n运行日志位置：\n%s"),
        resultText, (LPCTSTR)CAEntitiesLogPath());
    ::MessageBox(NULL, (LPCTSTR)message, title, MB_OK | MB_ICONINFORMATION);
}

static CString CAAsciiClassNameToCString(const char* pName)
{
    CString result;
    if (pName == NULL)
    {
        return result;
    }

    for (int i = 0; pName[i] != '\0'; ++i)
    {
        result += static_cast<TCHAR>(static_cast<unsigned char>(pName[i]));
    }
    return result;
}

static CString CAReadLayerNameById(
    const CRxDbObjectId& targetId,
    LPCTSTR fallbackText)
{
    CString result = fallbackText;
    if (targetId.isNull())
    {
        CAEntitiesWriteLog("Layer lookup skipped: target ObjectId is null");
        return result;
    }

    CRxDbLayerTableRecord* pRecord = NULL;
    CDraft::ErrorStatus status =
        crxdbOpenObject(pRecord, targetId, CRxDb::kForRead);
    CAEntitiesWriteStatus("open layer record by ObjectId", static_cast<int>(status));
    if (status != CDraft::eOk || pRecord == NULL)
    {
        if (pRecord != NULL)
        {
            pRecord->close();
        }
        return result;
    }

    CxCHAR* pName = NULL;
    status = pRecord->getName(pName);
    CAEntitiesWriteStatus("layer record getName", static_cast<int>(status));
    if (status == CDraft::eOk && pName != NULL && pName[0] != 0)
    {
        result = pName;
    }
    if (pName != NULL)
    {
        crxutDelString(pName);
    }
    pRecord->close();
    return result;
}

static CString CAReadLinetypeNameById(
    const CRxDbObjectId& targetId,
    LPCTSTR fallbackText)
{
    CString result = fallbackText;
    if (targetId.isNull())
    {
        CAEntitiesWriteLog("Linetype lookup skipped: target ObjectId is null");
        return result;
    }

    CRxDbLinetypeTableRecord* pRecord = NULL;
    CDraft::ErrorStatus status =
        crxdbOpenObject(pRecord, targetId, CRxDb::kForRead);
    CAEntitiesWriteStatus("open linetype record by ObjectId", static_cast<int>(status));
    if (status != CDraft::eOk || pRecord == NULL)
    {
        if (pRecord != NULL)
        {
            pRecord->close();
        }
        return result;
    }

    CxCHAR* pName = NULL;
    status = pRecord->getName(pName);
    CAEntitiesWriteStatus("linetype record getName", static_cast<int>(status));
    if (status == CDraft::eOk && pName != NULL && pName[0] != 0)
    {
        result = pName;
    }
    if (pName != NULL)
    {
        crxutDelString(pName);
    }
    pRecord->close();
    return result;
}

static CString CAFormatEntityLineWeight(CRxDb::LineWeight lineWeight)
{
    const int rawValue = static_cast<int>(lineWeight);
    CString result;

    switch (rawValue)
    {
    case CRxDb::kLnWtByLayer:
        result = _T("随层（ByLayer）");
        break;
    case CRxDb::kLnWtByBlock:
        result = _T("随块（ByBlock）");
        break;
    case CRxDb::kLnWtByLwDefault:
        result = _T("默认（ByLwDefault）");
        break;
    default:
        if (rawValue >= 0)
        {
            result.Format(_T("%d（%.2f mm）"), rawValue, rawValue / 100.0);
        }
        else
        {
            result.Format(_T("未知（%d）"), rawValue);
        }
        break;
    }

    return result;
}

static CString CAFormatEntityDetails(
    CRxDbEntity* pEntity,
    int entityIndex,
    int& runtimeTypeReadCount,
    int& unknownTypeCount,
    int& layerNameReadCount,
    int& linetypeNameReadCount)
{
    if (pEntity == NULL)
    {
        return CString(_T("(实体指针为空)"));
    }

    CRxClass* pRuntimeClass = pEntity->isA();
    const char* pClassIdentifier =
        (pRuntimeClass != NULL) ? pRuntimeClass->m_lpszClassName : NULL;
    CString className = CAAsciiClassNameToCString(pClassIdentifier);
    if (!className.IsEmpty())
    {
        ++runtimeTypeReadCount;
    }
    else
    {
        ++unknownTypeCount;
        className = _T("(无法识别)");
    }

    CString layerName = CAReadLayerNameById(
        pEntity->layerId(), _T("(无法读取图层)"));
    if (layerName != _T("(无法读取图层)"))
    {
        ++layerNameReadCount;
    }

    CString linetypeName = CAReadLinetypeNameById(
        pEntity->linetypeId(), _T("(无法读取线型)"));
    if (linetypeName != _T("(无法读取线型)"))
    {
        ++linetypeNameReadCount;
    }

    const int colorIndex = static_cast<int>(pEntity->colorIndex());
    const CString lineWeightText =
        CAFormatEntityLineWeight(pEntity->lineWeight());

    CString detailLine;
    detailLine.Format(
        _T("%d. 类型：%s；图层：%s；API颜色索引：%d；线型：%s；线宽：%s"),
        entityIndex,
        (LPCTSTR)className,
        (LPCTSTR)layerName,
        colorIndex,
        (LPCTSTR)linetypeName,
        (LPCTSTR)lineWeightText);
    return detailLine;
}

// -----------------------------------------------------------------------------
// CAENTITIES: read-only scan of model space (first 30 property records shown).
// -----------------------------------------------------------------------------
static void CmdCAEntities()
{
    CAEntitiesWriteLog("----- CAENTITIES read-only scan -----");
    CAEntitiesWriteLog("Stage 0: command entered");
    crxutPrintf(_T("\n[CAENTITIES] 开始只读扫描。"));

    CRxDbHostApplicationServices* pServices = crxdbHostApplicationServices();
    if (pServices == NULL)
    {
        CAEntitiesWriteLog("Failure: host application services is NULL");
        CAEntitiesShowMessage(_T("失败：无法取得数据库服务。"),
            _T("CAXA 助手 - CAENTITIES 诊断"));
        return;
    }

    CRxDbDatabase* pDatabase = pServices->workingDatabase();
    if (pDatabase == NULL)
    {
        CAEntitiesWriteLog("Failure: working database is NULL");
        CAEntitiesShowMessage(_T("失败：当前没有可用数据库。"),
            _T("CAXA 助手 - CAENTITIES 诊断"));
        return;
    }

    CRxDbBlockTable* pBlockTable = NULL;
    CDraft::ErrorStatus status =
        pDatabase->getBlockTable(pBlockTable, CRxDb::kForRead);
    CAEntitiesWriteStatus("getBlockTable status", static_cast<int>(status));
    if (status != CDraft::eOk || pBlockTable == NULL)
    {
        if (pBlockTable != NULL)
        {
            pBlockTable->close();
        }
        CAEntitiesShowMessage(_T("失败：无法读取块表。请查看诊断日志。"),
            _T("CAXA 助手 - CAENTITIES 诊断"));
        return;
    }

    CRxDbBlockTableRecord* pModelSpace = NULL;
    status = pBlockTable->getAt(CRXDB_MODEL_SPACE, pModelSpace, CRxDb::kForRead);
    pBlockTable->close();
    CAEntitiesWriteStatus("model space getAt status", static_cast<int>(status));
    if (status != CDraft::eOk || pModelSpace == NULL)
    {
        if (pModelSpace != NULL)
        {
            pModelSpace->close();
        }
        CAEntitiesShowMessage(_T("失败：无法打开模型空间。请查看诊断日志。"),
            _T("CAXA 助手 - CAENTITIES 诊断"));
        return;
    }

    CRxDbBlockTableRecordIterator* pEntityIter = NULL;
    status = pModelSpace->newIterator(pEntityIter, true, true);
    CAEntitiesWriteStatus("model space newIterator status", static_cast<int>(status));
    if (status != CDraft::eOk || pEntityIter == NULL)
    {
        if (pEntityIter != NULL)
        {
            delete pEntityIter;
        }
        pModelSpace->close();
        CAEntitiesShowMessage(_T("失败：无法创建实体遍历器。请查看诊断日志。"),
            _T("CAXA 助手 - CAENTITIES 诊断"));
        return;
    }

    int entityCount = 0;
    int unreadableCount = 0;
    int runtimeTypeReadCount = 0;
    int unknownTypeCount = 0;
    int layerNameReadCount = 0;
    int linetypeNameReadCount = 0;
    const int maxEntityDetails = 30;
    CString entityDetails;

    while (!pEntityIter->done())
    {
        CRxDbEntity* pEntity = NULL;
        status = pEntityIter->getEntity(pEntity, CRxDb::kForRead);
        if (status == CDraft::eOk && pEntity != NULL)
        {
            ++entityCount;
            if (entityCount <= maxEntityDetails)
            {
                CString detailLine = CAFormatEntityDetails(
                    pEntity, entityCount, runtimeTypeReadCount,
                    unknownTypeCount, layerNameReadCount, linetypeNameReadCount);
                if (!entityDetails.IsEmpty())
                {
                    entityDetails += _T("\n");
                }
                entityDetails += detailLine;
            }
        }
        else
        {
            ++unreadableCount;
        }

        if (pEntity != NULL)
        {
            pEntity->close();
        }
        pEntityIter->step();
    }

    delete pEntityIter;
    pModelSpace->close();

    CAEntitiesWriteStatus("Final model space entity count", entityCount);
    CAEntitiesWriteStatus("Final unreadable count", unreadableCount);
    CAEntitiesWriteStatus("Layer names read in displayed sample", layerNameReadCount);
    CAEntitiesWriteStatus("Linetype names read in displayed sample", linetypeNameReadCount);

    if (entityDetails.IsEmpty())
    {
        entityDetails = _T("(当前模型空间没有可显示的实体。)");
    }

    CString resultText;
    resultText.Format(
        _T("执行完成。\n模型空间实体总数：%d\n读取失败数量：%d"
           "\n前30个实体：类型读取成功 %d；无法识别 %d"
           "\n图层名称读取成功 %d；线型名称读取成功 %d"
           "\n\n实体属性（最多显示前30个）：\n%s"
           "\n\n本命令仅读取实体属性，没有修改图纸。"),
        entityCount, unreadableCount, runtimeTypeReadCount, unknownTypeCount,
        layerNameReadCount, linetypeNameReadCount, (LPCTSTR)entityDetails);

    CAEntitiesShowMessage(resultText, _T("CAXA 助手 - CAENTITIES 诊断"));
}

// -----------------------------------------------------------------------------
// CASELECT: read-only inspection of an operator-selected entity set.
// -----------------------------------------------------------------------------
static void CmdCASelectEntities()
{
    CAEntitiesWriteLog("----- CASELECT read-only selection scan -----");

    CRxApDocument* pDoc = (crxDocManager != NULL)
        ? crxDocManager->mdiActiveDocument()
        : NULL;
    if (pDoc == NULL || pDoc->database() == NULL)
    {
        CAEntitiesShowMessage(_T("失败：当前没有可用的活动图纸。"),
            _T("CAXA 助手 - CASELECT 诊断"));
        return;
    }

    crx_name selectionSet = { 0, 0 };
    const int selectionStatus =
        crxedSSGet(NULL, NULL, NULL, NULL, selectionSet);
    CAEntitiesWriteStatus("crxedSSGet status", selectionStatus);
    if (selectionStatus != RTNORM)
    {
        CAEntitiesShowMessage(_T("未完成选择；没有读取或修改任何实体。"),
            _T("CAXA 助手 - CASELECT 诊断"));
        return;
    }

    long selectedCount = 0;
    const int lengthStatus = crxedSSLength(selectionSet, &selectedCount);
    CAEntitiesWriteStatus("crxedSSLength status", lengthStatus);
    if (lengthStatus != RTNORM || selectedCount < 0)
    {
        crxedSSFree(selectionSet);
        CAEntitiesShowMessage(_T("失败：无法读取选择集长度。"),
            _T("CAXA 助手 - CASELECT 诊断"));
        return;
    }

    int readableCount = 0;
    int unreadableCount = 0;
    int runtimeTypeReadCount = 0;
    int unknownTypeCount = 0;
    int layerNameReadCount = 0;
    int linetypeNameReadCount = 0;
    const long maxEntityDetails = 30;
    CString entityDetails;

    for (long i = 0; i < selectedCount; ++i)
    {
        crx_name entityName = { 0, 0 };
        if (crxedSSName(selectionSet, i, entityName) != RTNORM)
        {
            ++unreadableCount;
            continue;
        }

        CRxDbObjectId entityId;
        CDraft::ErrorStatus status = crxdbGetObjectId(entityId, entityName);
        if (status != CDraft::eOk)
        {
            ++unreadableCount;
            continue;
        }

        CRxDbEntity* pEntity = NULL;
        status = crxdbOpenCRxDbEntity(pEntity, entityId, CRxDb::kForRead);
        if (status != CDraft::eOk || pEntity == NULL)
        {
            if (pEntity != NULL)
            {
                pEntity->close();
            }
            ++unreadableCount;
            continue;
        }

        ++readableCount;
        if (readableCount <= maxEntityDetails)
        {
            CString detailLine = CAFormatEntityDetails(
                pEntity, readableCount, runtimeTypeReadCount,
                unknownTypeCount, layerNameReadCount, linetypeNameReadCount);
            if (!entityDetails.IsEmpty())
            {
                entityDetails += _T("\n");
            }
            entityDetails += detailLine;
        }
        pEntity->close();
    }

    crxedSSFree(selectionSet);

    if (entityDetails.IsEmpty())
    {
        entityDetails = _T("(没有可显示的已选实体。)");
    }

    CString resultText;
    resultText.Format(
        _T("选择集读取完成。\n选择对象总数：%ld\n成功打开实体：%d\n读取失败：%d"
           "\n前30个实体：图层名称读取成功 %d；线型名称读取成功 %d"
           "\n\n实体属性（最多显示前30个）：\n%s"
           "\n\n本命令仅读取选择集，没有修改图纸。"),
        selectedCount, readableCount, unreadableCount,
        layerNameReadCount, linetypeNameReadCount, (LPCTSTR)entityDetails);

    CAEntitiesWriteStatus("selected entity count", static_cast<int>(selectedCount));
    CAEntitiesWriteStatus("readable selected entity count", readableCount);
    CAEntitiesWriteStatus("unreadable selected entity count", unreadableCount);
    CAEntitiesShowMessage(resultText, _T("CAXA 助手 - CASELECT 诊断"));
}

// -----------------------------------------------------------------------------
// CASETBYLAYER: change only the explicitly selected entities after confirmation.
// It does not save the drawing and does not modify nested subentities.
// -----------------------------------------------------------------------------
static void CmdCASetByLayer()
{
    int sourceColorIndex = 0;
    if (crxedGetInt(_T("\n输入要处理的源颜色索引（1-254）："),
        &sourceColorIndex) != RTNORM)
    {
        return;
    }
    // The current CAXA test returned raw color index 255 for a ByLayer entity.
    // Exclude 255 here rather than guessing whether it represents ACI 255 or ByLayer.
    if (sourceColorIndex < 1 || sourceColorIndex > 254)
    {
        CAEntitiesShowMessage(
            _T("源颜色索引必须为 1-254。\n当前版本暂不接受 255，以避免把测试中出现的 ByLayer 原始值误当作普通颜色。"),
            _T("CAXA 助手 - CASETBYLAYER"));
        return;
    }

    CxCHAR targetLayerName[256] = { 0 };
    if (crxedGetStringB(CAXA::kFalse,
        _T("\n输入已存在的目标图层名称："), targetLayerName,
        static_cast<int>(sizeof(targetLayerName) / sizeof(targetLayerName[0]))) != RTNORM)
    {
        return;
    }
    if (targetLayerName[0] == 0)
    {
        CAEntitiesShowMessage(_T("目标图层名称为空；没有修改图纸。"),
            _T("CAXA 助手 - CASETBYLAYER"));
        return;
    }

    CRxApDocument* pDoc = (crxDocManager != NULL)
        ? crxDocManager->mdiActiveDocument()
        : NULL;
    CRxDbDatabase* pDatabase = (pDoc != NULL) ? pDoc->database() : NULL;
    if (pDatabase == NULL)
    {
        CAEntitiesShowMessage(_T("失败：当前没有可用的活动图纸。"),
            _T("CAXA 助手 - CASETBYLAYER"));
        return;
    }

    CRxDbLayerTable* pLayerTable = NULL;
    CDraft::ErrorStatus status =
        pDatabase->getLayerTable(pLayerTable, CRxDb::kForRead);
    if (status != CDraft::eOk || pLayerTable == NULL)
    {
        if (pLayerTable != NULL)
        {
            pLayerTable->close();
        }
        CAEntitiesShowMessage(_T("失败：无法读取图层表；没有修改图纸。"),
            _T("CAXA 助手 - CASETBYLAYER"));
        return;
    }

    const bool targetLayerExists = pLayerTable->has(targetLayerName);
    pLayerTable->close();
    if (!targetLayerExists)
    {
        CString message;
        message.Format(_T("目标图层【%s】不存在；本命令不会自动新建图层。"),
            targetLayerName);
        CAEntitiesShowMessage(message, _T("CAXA 助手 - CASETBYLAYER"));
        return;
    }

    crx_name selectionSet = { 0, 0 };
    const int selectionStatus =
        crxedSSGet(NULL, NULL, NULL, NULL, selectionSet);
    if (selectionStatus != RTNORM)
    {
        CAEntitiesShowMessage(_T("未完成选择；没有修改任何实体。"),
            _T("CAXA 助手 - CASETBYLAYER"));
        return;
    }

    long selectedCount = 0;
    const int lengthStatus = crxedSSLength(selectionSet, &selectedCount);
    if (lengthStatus != RTNORM || selectedCount <= 0)
    {
        crxedSSFree(selectionSet);
        CAEntitiesShowMessage(_T("选择集为空或无法读取；没有修改图纸。"),
            _T("CAXA 助手 - CASETBYLAYER"));
        return;
    }

    // Preflight the selection read-only. Only objects whose API color index
    // exactly matches the requested source color are eligible for modification.
    int matchingCount = 0;
    int preflightUnreadableCount = 0;
    for (long i = 0; i < selectedCount; ++i)
    {
        crx_name entityName = { 0, 0 };
        if (crxedSSName(selectionSet, i, entityName) != RTNORM)
        {
            ++preflightUnreadableCount;
            continue;
        }

        CRxDbObjectId entityId;
        status = crxdbGetObjectId(entityId, entityName);
        if (status != CDraft::eOk)
        {
            ++preflightUnreadableCount;
            continue;
        }

        CRxDbEntity* pEntity = NULL;
        status = crxdbOpenCRxDbEntity(pEntity, entityId, CRxDb::kForRead);
        if (status != CDraft::eOk || pEntity == NULL)
        {
            if (pEntity != NULL)
            {
                pEntity->close();
            }
            ++preflightUnreadableCount;
            continue;
        }

        if (static_cast<int>(pEntity->colorIndex()) == sourceColorIndex)
        {
            ++matchingCount;
        }
        pEntity->close();
    }

    if (matchingCount <= 0)
    {
        crxedSSFree(selectionSet);
        CString message;
        message.Format(
            _T("选择集共 %ld 个对象；预检无法读取 %d 个。\n其余可读取对象中没有颜色索引为 %d 的实体。\n没有修改图纸。"),
            selectedCount, preflightUnreadableCount, sourceColorIndex);
        CAEntitiesShowMessage(message, _T("CAXA 助手 - CASETBYLAYER"));
        return;
    }

    CString confirmText;
    confirmText.Format(
        _T("即将检查当前选择集中的 %ld 个对象。\n"
           "源颜色索引：%d；匹配对象：%d；预检无法读取：%d\n"
           "目标图层：%s\n"
           "颜色、线型、线宽将设为随层（ByLayer）。\n\n"
           "只修改匹配源颜色的已选实体，不修改块内嵌套子实体。\n"
           "线型比例保持原值；图纸不会自动保存。\n"
           "注意：逐实体处理，不是整批原子事务；后续对象失败不会自动撤销先前成功修改。\n"
           "确认继续？"),
        selectedCount, sourceColorIndex, matchingCount,
        preflightUnreadableCount, targetLayerName);

    if (::MessageBox(NULL, (LPCTSTR)confirmText,
        _T("确认修改当前选择集"), MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES)
    {
        crxedSSFree(selectionSet);
        CAEntitiesWriteLog("CASETBYLAYER cancelled by operator");
        return;
    }

    CRxCmColor byLayerColor;
    status = byLayerColor.setColorMethod(CRxCmEntityColor::kByLayer);
    if (status != CDraft::eOk)
    {
        crxedSSFree(selectionSet);
        CAEntitiesShowMessage(_T("失败：无法构造随层颜色；没有修改图纸。"),
            _T("CAXA 助手 - CASETBYLAYER"));
        return;
    }

    int modifiedCount = 0;
    int skippedCount = 0;
    int failedCount = 0;
    int partialRollbackCount = 0;

    for (long i = 0; i < selectedCount; ++i)
    {
        crx_name entityName = { 0, 0 };
        if (crxedSSName(selectionSet, i, entityName) != RTNORM)
        {
            ++failedCount;
            continue;
        }

        CRxDbObjectId entityId;
        status = crxdbGetObjectId(entityId, entityName);
        if (status != CDraft::eOk)
        {
            ++failedCount;
            continue;
        }

        CRxDbEntity* pEntity = NULL;
        status = crxdbOpenCRxDbEntity(pEntity, entityId, CRxDb::kForWrite);
        if (status != CDraft::eOk || pEntity == NULL)
        {
            if (pEntity != NULL)
            {
                pEntity->close();
            }
            ++failedCount;
            continue;
        }

        // Re-check the color after opening for write in case the drawing changed
        // between preflight and modification.
        const int currentColorIndex = static_cast<int>(pEntity->colorIndex());
        if (currentColorIndex != sourceColorIndex)
        {
            pEntity->close();
            ++skippedCount;
            continue;
        }

        const CString oldLayerName = CAReadLayerNameById(
            pEntity->layerId(), _T(""));
        const CString oldLinetypeName = CAReadLinetypeNameById(
            pEntity->linetypeId(), _T(""));
        const CRxDb::LineWeight oldLineWeight = pEntity->lineWeight();

        if (oldLayerName.IsEmpty() || oldLinetypeName.IsEmpty())
        {
            pEntity->close();
            ++failedCount;
            CAEntitiesWriteLog("Skipped matching entity: original layer/linetype could not be read for rollback");
            continue;
        }

        const CDraft::ErrorStatus layerStatus =
            pEntity->setLayer(targetLayerName, CAXA::kFalse, false);
        const CDraft::ErrorStatus linetypeStatus =
            pEntity->setLinetype(_T("ByLayer"), CAXA::kFalse);
        const CDraft::ErrorStatus lineWeightStatus =
            pEntity->setLineWeight(CRxDb::kLnWtByLayer, CAXA::kFalse);
        const CDraft::ErrorStatus colorStatus =
            pEntity->setColor(byLayerColor, CAXA::kFalse);

        if (layerStatus == CDraft::eOk
            && linetypeStatus == CDraft::eOk
            && lineWeightStatus == CDraft::eOk
            && colorStatus == CDraft::eOk)
        {
            ++modifiedCount;
        }
        else
        {
            // The source filter restricts the original color to a numeric ACI
            // index (1-254), so setColorIndex can restore that original value.
            bool rollbackOk = true;
            if (pEntity->setLayer(oldLayerName, CAXA::kFalse, false) != CDraft::eOk)
            {
                rollbackOk = false;
            }
            if (pEntity->setLinetype(oldLinetypeName, CAXA::kFalse) != CDraft::eOk)
            {
                rollbackOk = false;
            }
            if (pEntity->setLineWeight(oldLineWeight, CAXA::kFalse) != CDraft::eOk)
            {
                rollbackOk = false;
            }
            if (pEntity->setColorIndex(
                static_cast<CAXA::UInt16>(sourceColorIndex), CAXA::kFalse) != CDraft::eOk)
            {
                rollbackOk = false;
            }

            if (rollbackOk)
            {
                ++failedCount;
            }
            else
            {
                ++partialRollbackCount;
                CAEntitiesWriteLog("WARNING: entity property update and rollback were not fully successful");
            }
        }

        pEntity->close();
    }

    crxedSSFree(selectionSet);

    CString resultText;
    resultText.Format(
        _T("执行完成。\n选择对象：%ld\n源颜色索引：%d\n匹配对象：%d"
           "\n预检无法读取：%d\n成功修改：%d"
           "\n未匹配/跳过：%d\n失败（未修改/已尝试恢复）：%d\n恢复不完整：%d"
           "\n\n修改内容：目标图层 + 颜色/线型/线宽随层。"
           "\n线型比例保持原值；图纸未自动保存。"),
        selectedCount, sourceColorIndex, matchingCount,
        preflightUnreadableCount, modifiedCount,
        skippedCount, failedCount, partialRollbackCount);

    CAEntitiesWriteStatus("CASETBYLAYER matching count", matchingCount);
    CAEntitiesWriteStatus("CASETBYLAYER modified count", modifiedCount);
    CAEntitiesWriteStatus("CASETBYLAYER skipped count", skippedCount);
    CAEntitiesWriteStatus("CASETBYLAYER failed count", failedCount);
    CAEntitiesWriteStatus("CASETBYLAYER partial rollback count", partialRollbackCount);
    CAEntitiesShowMessage(resultText, _T("CAXA 助手 - CASETBYLAYER"));
}

// -----------------------------------------------------------------------------
// CRX application entry point and command registration.
// -----------------------------------------------------------------------------
class CCAXAHelperApp : public AcRxArxApp
{
public:
    CCAXAHelperApp() : AcRxArxApp()
    {
    }

    virtual AcRx::AppRetCode On_kInitAppMsg(void* pkt)
    {
        AcRx::AppRetCode retCode = AcRxArxApp::On_kInitAppMsg(pkt);

        crxedRegCmds->addCommand(
            _T("CAXAHelper"), _T("GCAHELP"), _T("CAHELP"),
            CRX_CMD_MODAL, &CmdCAHelp);

        crxedRegCmds->addCommand(
            _T("CAXAHelper"), _T("GCAINFO"), _T("CAINFO"),
            CRX_CMD_MODAL, &CmdCAInfo);

        crxedRegCmds->addCommand(
            _T("CAXAHelper"), _T("GCALAYERS"), _T("CALAYERS"),
            CRX_CMD_MODAL, &CmdCALayers);

        crxedRegCmds->addCommand(
            _T("CAXAHelper"), _T("GCAENTITIES"), _T("CAENTITIES"),
            CRX_CMD_MODAL, &CmdCAEntities);

        crxedRegCmds->addCommand(
            _T("CAXAHelper"), _T("GCASELECT"), _T("CASELECT"),
            CRX_CMD_MODAL, &CmdCASelectEntities);

        crxedRegCmds->addCommand(
            _T("CAXAHelper"), _T("GCASETBYLAYER"), _T("CASETBYLAYER"),
            CRX_CMD_MODAL, &CmdCASetByLayer);

        crxutPrintf(_T("\n[CAXA 助手] 加载成功。输入 CAHELP 查看命令。"));
        return retCode;
    }

    virtual AcRx::AppRetCode On_kUnloadAppMsg(void* pkt)
    {
        AcRx::AppRetCode retCode = AcRxArxApp::On_kUnloadAppMsg(pkt);
        crxedRegCmds->removeGroup(_T("CAXAHelper"));
        return retCode;
    }

    virtual void RegisterServerComponents()
    {
    }
};

IMPLEMENT_ARX_ENTRYPOINT(CCAXAHelperApp)
