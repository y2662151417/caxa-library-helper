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
    crxutPrintf(_T("\nCAENTITIES  - 只读统计模型空间实体数量及前30个实体类型"));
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
static void CmdCAEntities()
{
    CAEntitiesWriteLog("----- CAENTITIES diagnostic run -----");
    CAEntitiesWriteLog("Stage 0: command entered");
    crxutPrintf(_T("\n[CAENTITIES诊断] 阶段 0：命令已进入。"));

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
    crxutPrintf(_T("\n[CAENTITIES诊断] 阶段 1：已取得当前数据库。"));

    CRxDbBlockTable* pBlockTable = NULL;
    CAEntitiesWriteLog("Stage 2: before getBlockTable");
    CDraft::ErrorStatus status =
        pDatabase->getBlockTable(pBlockTable, CRxDb::kForRead);
    CAEntitiesWriteStatus("Stage 2: getBlockTable status", static_cast<int>(status));
    crxutPrintf(_T("\n[CAENTITIES诊断] 阶段 2：getBlockTable 状态=%d。"),
        static_cast<int>(status));

    if (status != CDraft::eOk || pBlockTable == NULL)
    {
        if (pBlockTable != NULL)
        {
            pBlockTable->close();
        }
        CAEntitiesShowMessage(_T("失败：无法读取块表。请查看诊断日志中的最后阶段。"));
        return;
    }

    CRxDbBlockTableRecord* pModelSpace = NULL;
    CAEntitiesWriteLog("Stage 3: before opening model space");
    status = pBlockTable->getAt(
        CRXDB_MODEL_SPACE, pModelSpace, CRxDb::kForRead);
    pBlockTable->close();
    CAEntitiesWriteStatus("Stage 3: model space getAt status", static_cast<int>(status));

    crxutPrintf(_T("\n[CAENTITIES诊断] 阶段 3：打开模型空间状态=%d。"),
        static_cast<int>(status));

    if (status != CDraft::eOk || pModelSpace == NULL)
    {
        if (pModelSpace != NULL)
        {
            pModelSpace->close();
        }
        CAEntitiesShowMessage(_T("失败：无法打开模型空间。请查看诊断日志中的最后阶段。"));
        return;
    }

    CRxDbBlockTableRecordIterator* pEntityIter = NULL;
    CAEntitiesWriteLog("Stage 4: before creating model space iterator");
    status = pModelSpace->newIterator(pEntityIter, true, true);
    CAEntitiesWriteStatus("Stage 4: newIterator status", static_cast<int>(status));
    crxutPrintf(_T("\n[CAENTITIES诊断] 阶段 4：newIterator 状态=%d。"),
        static_cast<int>(status));

    if (status != CDraft::eOk || pEntityIter == NULL)
    {
        if (pEntityIter != NULL)
        {
            delete pEntityIter;
        }
        pModelSpace->close();
        CAEntitiesShowMessage(_T("失败：无法创建实体遍历器。请查看诊断日志中的最后阶段。"));
        return;
    }

    int entityCount = 0;
    int unreadableCount = 0;
    int runtimeTypeReadCount = 0;
    int unknownTypeCount = 0;
    const int maxRuntimeTypeDetails = 30;
    CString entityTypeDetails;

    CAEntitiesWriteLog("Stage 4 complete: iterator created; entering entity loop");

    while (!pEntityIter->done())
    {
        CRxDbEntity* pEntity = NULL;
        status = pEntityIter->getEntity(pEntity, CRxDb::kForRead);

        if (status == CDraft::eOk && pEntity != NULL)
        {
            ++entityCount;

            // Limit RTTI inspection to the first 30 successfully opened entities.
            // The entity remains open while isA() and CRxClass::name() are queried.
            if (entityCount <= maxRuntimeTypeDetails)
            {
                CAEntitiesWriteStatus("Runtime type lookup begins for entity", entityCount);

                CRxClass* pRuntimeClass = pEntity->isA();
                CAEntitiesWriteLog("Runtime type lookup: CRxObject::isA returned");

                const CxCHAR* pTypeName = NULL;
                if (pRuntimeClass != NULL)
                {
                    CAEntitiesWriteLog("Runtime type lookup: before CRxClass::name");
                    pTypeName = pRuntimeClass->name();
                    CAEntitiesWriteLog("Runtime type lookup: CRxClass::name returned");
                }

                if (pTypeName != NULL && pTypeName[0] != 0)
                {
                    CString typeLine;
                    typeLine.Format(_T("%d. %s"), entityCount, pTypeName);

                    if (!entityTypeDetails.IsEmpty())
                    {
                        entityTypeDetails += _T("\n");
                    }
                    entityTypeDetails += typeLine;
                    ++runtimeTypeReadCount;

                    crxutPrintf(_T("\n实体 %d 类型：%s"), entityCount, pTypeName);
                }
                else
                {
                    CString typeLine;
                    typeLine.Format(_T("%d. (无法识别类型)"), entityCount);

                    if (!entityTypeDetails.IsEmpty())
                    {
                        entityTypeDetails += _T("\n");
                    }
                    entityTypeDetails += typeLine;
                    ++unknownTypeCount;

                    crxutPrintf(_T("\n实体 %d 类型：无法识别"), entityCount);
                }

                // m_lpszClassName is the SDK's narrow class identifier; keep it
                // in the diagnostic log for post-run or post-crash review.
                char typeLogLine[256] = { 0 };
                if (pRuntimeClass != NULL && pRuntimeClass->m_lpszClassName != NULL)
                {
                    sprintf_s(typeLogLine, sizeof(typeLogLine),
                        "Entity %d runtime class: %s",
                        entityCount, pRuntimeClass->m_lpszClassName);
                }
                else
                {
                    sprintf_s(typeLogLine, sizeof(typeLogLine),
                        "Entity %d runtime class: <unknown>", entityCount);
                }
                CAEntitiesWriteLog(typeLogLine);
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

    CAEntitiesWriteLog("Stage 5: entity loop completed");
    CAEntitiesWriteStatus("Final entity count", entityCount);
    CAEntitiesWriteStatus("Final unreadable count", unreadableCount);
    CAEntitiesWriteStatus("Runtime type names read", runtimeTypeReadCount);
    CAEntitiesWriteStatus("Runtime type names unavailable", unknownTypeCount);
    CAEntitiesWriteStatus(
        "Entities beyond the first 30 without expanded type details",
        (entityCount > maxRuntimeTypeDetails)
            ? entityCount - maxRuntimeTypeDetails
            : 0);

    crxutPrintf(_T("\n[CAENTITIES诊断] 阶段 5：遍历完成。"));
    crxutPrintf(_T("\n模型空间实体总数：%d"), entityCount);
    crxutPrintf(_T("\n读取失败数量：%d"), unreadableCount);
    crxutPrintf(_T("\n前30个实体中成功读取类型：%d"), runtimeTypeReadCount);
    crxutPrintf(_T("\n前30个实体中无法识别类型：%d"), unknownTypeCount);
    crxutPrintf(_T("\n本命令只读取实体运行时类型，不修改图纸。"));

    CString typeDetailsForMessage = entityTypeDetails;
    if (typeDetailsForMessage.IsEmpty())
    {
        typeDetailsForMessage = _T("(当前模型空间没有可显示的实体类型。)");
    }

    CString resultText;
    resultText.Format(
        _T("执行完成。\n模型空间实体总数：%d\n读取失败数量：%d"
           "\n前30个实体中成功读取类型：%d\n前30个实体中无法识别类型：%d"
           "\n\n实体运行时类型（最多显示前30个）：\n%s"
           "\n\n本命令仅读取实体运行时类型，没有修改图纸。"),
        entityCount,
        unreadableCount,
        runtimeTypeReadCount,
        unknownTypeCount,
        (LPCTSTR)typeDetailsForMessage);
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
