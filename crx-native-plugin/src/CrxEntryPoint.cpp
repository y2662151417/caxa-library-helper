#include "StdAfx.h"

#include "crxutcds.h"
#include "crxdocman.h"
#include "dbapserv.h"
#include "dbsymtb.h"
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
    crxutPrintf(_T("\nCAENTITIES  - 只读统计实体类型、图层、颜色索引、线型和线宽"));
    crxutPrintf(_T("\n当前版本仅执行读取操作，不修改图纸。"));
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
// CALAYERS: read layer names and color indexes from the active drawing.
// No layer, entity, or drawing property is changed by this command.
// -----------------------------------------------------------------------------
static void CmdCALayers()
{
    CRxApDocument* pDoc = (crxDocManager != NULL)
        ? crxDocManager->mdiActiveDocument()
        : NULL;

    if (pDoc == NULL || pDoc->database() == NULL)
    {
        crxutPrintf(_T("\n[CAXA 助手] 当前没有可读取的活动图纸。"));
        return;
    }

    CRxDbLayerTable* pLayerTable = NULL;
    if (pDoc->database()->getSymbolTable(pLayerTable, CRxDb::kForRead) != CDraft::eOk
        || pLayerTable == NULL)
    {
        crxutPrintf(_T("\n[CAXA 助手] 无法读取当前图纸的图层表。"));
        return;
    }

    CRxDbLayerTableIterator* pIter = NULL;
    if (pLayerTable->newIterator(pIter) != CDraft::eOk || pIter == NULL)
    {
        if (pIter != NULL)
        {
            delete pIter;
        }
        pLayerTable->close();
        crxutPrintf(_T("\n[CAXA 助手] 无法创建图层遍历器。"));
        return;
    }

    crxutPrintf(_T("\n========== 当前图纸图层 =========="));
    int layerCount = 0;

    for (; !pIter->done(); pIter->step())
    {
        CRxDbLayerTableRecord* pRecord = NULL;
        if (pIter->getRecord(pRecord, CRxDb::kForRead) != CDraft::eOk
            || pRecord == NULL)
        {
            if (pRecord != NULL)
            {
                pRecord->close();
            }
            continue;
        }

        CxCHAR* pLayerName = NULL;
        pRecord->getName(pLayerName);
        const int colorIndex = pRecord->color().colorIndex();

        crxutPrintf(_T("\n%3d. 图层：%s    颜色索引：%d"),
            layerCount + 1,
            (pLayerName != NULL) ? pLayerName : _T("(无法读取名称)"),
            colorIndex);

        if (pLayerName != NULL)
        {
            free(pLayerName);
        }

        pRecord->close();
        ++layerCount;
    }

    delete pIter;
    pLayerTable->close();

    crxutPrintf(_T("\n图层总数：%d"), layerCount);
    crxutPrintf(_T("\n=================================="));
}


// -----------------------------------------------------------------------------
// CAENTITIES diagnostic output helpers.
// Keep a flushed log in the user's temporary directory because the CAXA command
// line may clear or hide crxutPrintf output immediately after command execution.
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
    WriteFile(
        hFile,
        message,
        static_cast<DWORD>(lstrlenA(message)),
        &bytesWritten,
        NULL);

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

static void CAEntitiesShowMessage(const CxCHAR* resultText)
{
    CString message;
    message.Format(
        _T("%s\n\n诊断日志位置：\n%s"),
        resultText,
        (LPCTSTR)CAEntitiesLogPath());

    ::MessageBox(
        NULL,
        (LPCTSTR)message,
        _T("CAXA 助手 - CAENTITIES 诊断"),
        MB_OK | MB_ICONINFORMATION);
}

// -----------------------------------------------------------------------------
// CAENTITIES: minimal read-only diagnostic version.
// It intentionally follows the official GetEntsOnLayer sample's database,
// block-table, model-space and iterator sequence. No layer/linetype mapping
// and no entity property APIs are used in this diagnostic build.
// -----------------------------------------------------------------------------
// Convert the SDK's narrow runtime class identifier (ASCII class name)
// into the Unicode CString used by this project. The localized name() value is
// intentionally not used as the canonical class identifier.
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

// Resolve a layer name by comparing symbol-table record IDs. Use the typed
// layer iterator and typed record accessor; this avoids relying on the generic
// base getRecord() path that returned no names in the user's CAXA 2024 test.
static CString CAReadLayerNameById(
    CRxDbLayerTable* pTable,
    const CRxDbObjectId& targetId,
    LPCTSTR fallbackText)
{
    CString result = fallbackText;
    if (pTable == NULL || targetId.isNull())
    {
        CAEntitiesWriteLog("Layer lookup skipped: table or target ID is null");
        return result;
    }

    CRxDbLayerTableIterator* pIter = NULL;
    CDraft::ErrorStatus status = pTable->newIterator(pIter, true, true);
    CAEntitiesWriteStatus("layer newIterator status", static_cast<int>(status));
    if (status != CDraft::eOk || pIter == NULL)
    {
        if (pIter != NULL)
        {
            delete pIter;
        }
        return result;
    }

    bool found = false;
    while (!pIter->done())
    {
        CRxDbObjectId currentId;
        status = pIter->getRecordId(currentId);
        if (status != CDraft::eOk)
        {
            CAEntitiesWriteStatus("layer getRecordId status", static_cast<int>(status));
        }
        else if (currentId == targetId)
        {
            found = true;

            CRxDbLayerTableRecord* pRecord = NULL;
            status = pIter->getRecord(pRecord, CRxDb::kForRead);
            CAEntitiesWriteStatus("layer getRecord status", static_cast<int>(status));
            if (status == CDraft::eOk && pRecord != NULL)
            {
                CxCHAR* pName = NULL;
                status = pRecord->getName(pName);
                CAEntitiesWriteStatus("layer getName status", static_cast<int>(status));
                if (status == CDraft::eOk && pName != NULL && pName[0] != 0)
                {
                    result = pName;
                }
                if (pName != NULL)
                {
                    free(pName);
                }
                pRecord->close();
            }
            else if (pRecord != NULL)
            {
                pRecord->close();
            }
            break;
        }

        pIter->step();
    }

    if (!found)
    {
        CAEntitiesWriteLog("Layer table: entity layer ID did not match a table record");
    }

    delete pIter;
    return result;
}

// Resolve a linetype name using its typed iterator and record accessor.
static CString CAReadLinetypeNameById(
    CRxDbLinetypeTable* pTable,
    const CRxDbObjectId& targetId,
    LPCTSTR fallbackText)
{
    CString result = fallbackText;
    if (pTable == NULL || targetId.isNull())
    {
        CAEntitiesWriteLog("Linetype lookup skipped: table or target ID is null");
        return result;
    }

    CRxDbLinetypeTableIterator* pIter = NULL;
    CDraft::ErrorStatus status = pTable->newIterator(pIter, true, true);
    CAEntitiesWriteStatus("linetype newIterator status", static_cast<int>(status));
    if (status != CDraft::eOk || pIter == NULL)
    {
        if (pIter != NULL)
        {
            delete pIter;
        }
        return result;
    }

    bool found = false;
    while (!pIter->done())
    {
        CRxDbObjectId currentId;
        status = pIter->getRecordId(currentId);
        if (status != CDraft::eOk)
        {
            CAEntitiesWriteStatus("linetype getRecordId status", static_cast<int>(status));
        }
        else if (currentId == targetId)
        {
            found = true;

            CRxDbLinetypeTableRecord* pRecord = NULL;
            status = pIter->getRecord(pRecord, CRxDb::kForRead);
            CAEntitiesWriteStatus("linetype getRecord status", static_cast<int>(status));
            if (status == CDraft::eOk && pRecord != NULL)
            {
                CxCHAR* pName = NULL;
                status = pRecord->getName(pName);
                CAEntitiesWriteStatus("linetype getName status", static_cast<int>(status));
                if (status == CDraft::eOk && pName != NULL && pName[0] != 0)
                {
                    result = pName;
                }
                if (pName != NULL)
                {
                    free(pName);
                }
                pRecord->close();
            }
            else if (pRecord != NULL)
            {
                pRecord->close();
            }
            break;
        }

        pIter->step();
    }

    if (!found)
    {
        CAEntitiesWriteLog("Linetype table: entity linetype ID did not match a table record");
    }

    delete pIter;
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

static void CmdCAEntities()
{
    CAEntitiesWriteLog("----- CAENTITIES read-only scan -----");
    CAEntitiesWriteLog("Stage 0: command entered");
    crxutPrintf(_T("\n[CAENTITIES] 开始只读扫描。"));

    CRxDbHostApplicationServices* pServices = crxdbHostApplicationServices();
    if (pServices == NULL)
    {
        CAEntitiesWriteLog("Failure: host application services is NULL");
        CAEntitiesShowMessage(_T("失败：无法取得数据库服务。"));
        return;
    }

    CRxDbDatabase* pDatabase = pServices->workingDatabase();
    if (pDatabase == NULL)
    {
        CAEntitiesWriteLog("Failure: working database is NULL");
        CAEntitiesShowMessage(_T("失败：当前没有可用数据库。"));
        return;
    }
    CAEntitiesWriteLog("Stage 1: working database acquired");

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
        CAEntitiesShowMessage(_T("失败：无法读取块表。请查看诊断日志。"));
        return;
    }

    CRxDbBlockTableRecord* pModelSpace = NULL;
    status = pBlockTable->getAt(
        CRXDB_MODEL_SPACE, pModelSpace, CRxDb::kForRead);
    pBlockTable->close();
    CAEntitiesWriteStatus("model space getAt status", static_cast<int>(status));
    if (status != CDraft::eOk || pModelSpace == NULL)
    {
        if (pModelSpace != NULL)
        {
            pModelSpace->close();
        }
        CAEntitiesShowMessage(_T("失败：无法打开模型空间。请查看诊断日志。"));
        return;
    }

    CRxDbBlockTableRecordIterator* pEntityIter = NULL;
    status = pModelSpace->newIterator(pEntityIter, true, true);
    CAEntitiesWriteStatus("newIterator status", static_cast<int>(status));
    if (status != CDraft::eOk || pEntityIter == NULL)
    {
        if (pEntityIter != NULL)
        {
            delete pEntityIter;
        }
        pModelSpace->close();
        CAEntitiesShowMessage(_T("失败：无法创建实体遍历器。请查看诊断日志。"));
        return;
    }

    // Open both symbol tables once for read. If one cannot be opened, entity
    // counting continues and only that property is reported as unavailable.
    CRxDbSymbolTable* pLayerSymbolTable = NULL;
    const CDraft::ErrorStatus layerTableStatus =
        pDatabase->getLayerTable(pLayerSymbolTable, CRxDb::kForRead);
    CAEntitiesWriteStatus("getLayerTable status", static_cast<int>(layerTableStatus));
    CRxDbLayerTable* pLayerTable =
        (layerTableStatus == CDraft::eOk && pLayerSymbolTable != NULL)
        ? CRxDbLayerTable::cast(pLayerSymbolTable)
        : NULL;
    if (pLayerTable == NULL)
    {
        CAEntitiesWriteLog("Layer table cast/open failed");
        if (pLayerSymbolTable != NULL)
        {
            pLayerSymbolTable->close();
        }
        pLayerSymbolTable = NULL;
    }

    CRxDbSymbolTable* pLinetypeSymbolTable = NULL;
    const CDraft::ErrorStatus linetypeTableStatus =
        pDatabase->getLinetypeTable(pLinetypeSymbolTable, CRxDb::kForRead);
    CAEntitiesWriteStatus("getLinetypeTable status", static_cast<int>(linetypeTableStatus));
    CRxDbLinetypeTable* pLinetypeTable =
        (linetypeTableStatus == CDraft::eOk && pLinetypeSymbolTable != NULL)
        ? CRxDbLinetypeTable::cast(pLinetypeSymbolTable)
        : NULL;
    if (pLinetypeTable == NULL)
    {
        CAEntitiesWriteLog("Linetype table cast/open failed");
        if (pLinetypeSymbolTable != NULL)
        {
            pLinetypeSymbolTable->close();
        }
        pLinetypeSymbolTable = NULL;
    }

    int entityCount = 0;
    int unreadableCount = 0;
    int runtimeTypeReadCount = 0;
    int unknownTypeCount = 0;
    int layerNameReadCount = 0;
    int linetypeNameReadCount = 0;
    const int maxEntityDetails = 30;
    CString entityDetails;

    CAEntitiesWriteLog("Stage 4 complete: entering entity loop");

    while (!pEntityIter->done())
    {
        CRxDbEntity* pEntity = NULL;
        status = pEntityIter->getEntity(pEntity, CRxDb::kForRead);

        if (status == CDraft::eOk && pEntity != NULL)
        {
            ++entityCount;

            if (entityCount <= maxEntityDetails)
            {
                // Use the canonical narrow class identifier. The localized
                // CRxClass::name() display string was malformed in the live test.
                CAEntitiesWriteStatus("Runtime class lookup begins", entityCount);
                CRxClass* pRuntimeClass = pEntity->isA();
                CAEntitiesWriteLog("CRxObject::isA returned");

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
                    pLayerTable, pEntity->layerId(), _T("(无法读取图层)"));
                if (layerName != _T("(无法读取图层)"))
                {
                    ++layerNameReadCount;
                }

                CString linetypeName = CAReadLinetypeNameById(
                    pLinetypeTable, pEntity->linetypeId(), _T("(无法读取线型)"));
                if (linetypeName != _T("(无法读取线型)"))
                {
                    ++linetypeNameReadCount;
                }

                // Only the exported raw color index is read. Do not infer
                // TrueColor or ByLayer/ByBlock from this value.
                const int colorIndex = static_cast<int>(pEntity->colorIndex());
                const CString lineWeightText =
                    CAFormatEntityLineWeight(pEntity->lineWeight());

                CString detailLine;
                detailLine.Format(
                    _T("%d. 类型：%s；图层：%s；颜色索引：%d；线型：%s；线宽：%s"),
                    entityCount,
                    (LPCTSTR)className,
                    (LPCTSTR)layerName,
                    colorIndex,
                    (LPCTSTR)linetypeName,
                    (LPCTSTR)lineWeightText);

                if (!entityDetails.IsEmpty())
                {
                    entityDetails += _T("\n");
                }
                entityDetails += detailLine;

                CAEntitiesWriteLog("Read entity runtime class, layer, color index, linetype and lineweight");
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

    if (pLayerSymbolTable != NULL)
    {
        pLayerSymbolTable->close();
    }
    if (pLinetypeSymbolTable != NULL)
    {
        pLinetypeSymbolTable->close();
    }

    CAEntitiesWriteLog("Stage 5: entity loop completed");
    CAEntitiesWriteStatus("Final entity count", entityCount);
    CAEntitiesWriteStatus("Final unreadable count", unreadableCount);
    CAEntitiesWriteStatus("Runtime class identifiers read", runtimeTypeReadCount);
    CAEntitiesWriteStatus("Runtime class identifiers unavailable", unknownTypeCount);
    CAEntitiesWriteStatus("Layer names read", layerNameReadCount);
    CAEntitiesWriteStatus("Linetype names read", linetypeNameReadCount);

    CString detailsForMessage = entityDetails;
    if (detailsForMessage.IsEmpty())
    {
        detailsForMessage = _T("(当前模型空间没有可显示的实体。)");
    }

    CString resultText;
    resultText.Format(
        _T("执行完成。\n模型空间实体总数：%d\n读取失败数量：%d"
           "\n类型标识读取成功：%d；无法识别：%d"
           "\n图层名称读取成功：%d；线型名称读取成功：%d"
           "\n\n实体属性（最多显示前30个）：\n%s"
           "\n\n本命令仅读取实体属性，没有修改图纸。"),
        entityCount,
        unreadableCount,
        runtimeTypeReadCount,
        unknownTypeCount,
        layerNameReadCount,
        linetypeNameReadCount,
        (LPCTSTR)detailsForMessage);

    CAEntitiesShowMessage(resultText);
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
