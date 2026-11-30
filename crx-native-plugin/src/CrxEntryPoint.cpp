#include "StdAfx.h"

#include "crxutcds.h"
#include "crxdocman.h"
#include "dbapserv.h"
#include "dbsymtb.h"
#include "dbcolor.h"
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
    crxutPrintf(_T("\nCAENTITIES  - 只读统计模型空间实体及其图层、颜色、线型和线宽"));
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
// CAENTITIES: minimal read-only diagnostic version.
// It intentionally follows the official GetEntsOnLayer sample's database,
// block-table, model-space and iterator sequence. No layer/linetype mapping
// and no entity property APIs are used in this diagnostic build.
// -----------------------------------------------------------------------------
static void CmdCAEntities()
{
    crxutPrintf(_T("\\n[CAENTITIES诊断] 阶段 0：命令已进入。"));

    CRxDbHostApplicationServices* pServices = crxdbHostApplicationServices();
    if (pServices == NULL)
    {
        crxutPrintf(_T("\\n[CAENTITIES诊断] 失败：无法取得数据库服务。"));
        return;
    }

    CRxDbDatabase* pDatabase = pServices->workingDatabase();
    if (pDatabase == NULL)
    {
        crxutPrintf(_T("\\n[CAENTITIES诊断] 失败：当前没有可用数据库。"));
        return;
    }
    crxutPrintf(_T("\\n[CAENTITIES诊断] 阶段 1：已取得当前数据库。"));

    CRxDbBlockTable* pBlockTable = NULL;
    CDraft::ErrorStatus status =
        pDatabase->getBlockTable(pBlockTable, CRxDb::kForRead);
    crxutPrintf(_T("\\n[CAENTITIES诊断] 阶段 2：getBlockTable 状态=%d。"),
        static_cast<int>(status));

    if (status != CDraft::eOk || pBlockTable == NULL)
    {
        if (pBlockTable != NULL)
        {
            pBlockTable->close();
        }
        crxutPrintf(_T("\\n[CAENTITIES诊断] 失败：无法读取块表。"));
        return;
    }

    CRxDbBlockTableRecord* pModelSpace = NULL;
    status = pBlockTable->getAt(
        CRXDB_MODEL_SPACE, pModelSpace, CRxDb::kForRead);
    pBlockTable->close();

    crxutPrintf(_T("\\n[CAENTITIES诊断] 阶段 3：打开模型空间状态=%d。"),
        static_cast<int>(status));

    if (status != CDraft::eOk || pModelSpace == NULL)
    {
        if (pModelSpace != NULL)
        {
            pModelSpace->close();
        }
        crxutPrintf(_T("\\n[CAENTITIES诊断] 失败：无法打开模型空间。"));
        return;
    }

    CRxDbBlockTableRecordIterator* pEntityIter = NULL;
    status = pModelSpace->newIterator(pEntityIter, true, true);
    crxutPrintf(_T("\\n[CAENTITIES诊断] 阶段 4：newIterator 状态=%d。"),
        static_cast<int>(status));

    if (status != CDraft::eOk || pEntityIter == NULL)
    {
        if (pEntityIter != NULL)
        {
            delete pEntityIter;
        }
        pModelSpace->close();
        crxutPrintf(_T("\\n[CAENTITIES诊断] 失败：无法创建实体遍历器。"));
        return;
    }

    int entityCount = 0;
    int unreadableCount = 0;

    while (!pEntityIter->done())
    {
        CRxDbEntity* pEntity = NULL;
        status = pEntityIter->getEntity(pEntity, CRxDb::kForRead);

        if (status == CDraft::eOk && pEntity != NULL)
        {
            ++entityCount;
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

    crxutPrintf(_T("\\n[CAENTITIES诊断] 阶段 5：遍历完成。"));
    crxutPrintf(_T("\\n模型空间实体总数：%d"), entityCount);
    crxutPrintf(_T("\\n读取失败数量：%d"), unreadableCount);
    crxutPrintf(_T("\\n本诊断命令仅统计实体数量，不读取实体属性，也不修改图纸。"));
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
