#include "StdAfx.h"

#include "crxutcds.h"
#include "crxdocman.h"
#include "dbapserv.h"
#include "dbsymtb.h"

// -----------------------------------------------------------------------------
// CAHELP: list the commands currently provided by this first development build.
// -----------------------------------------------------------------------------
static void CmdCAHelp()
{
    crxutPrintf(_T("\n========== CAXA 助手 =========="));
    crxutPrintf(_T("\nCAHELP   - 显示助手命令说明"));
    crxutPrintf(_T("\nCAINFO   - 读取当前图纸名称和完整路径"));
    crxutPrintf(_T("\nCALAYERS - 读取当前图纸的图层名称和颜色索引"));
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
    pDoc->database()->getLayerTable(pLayerTable, CRxDb::kForRead);
    if (pLayerTable == NULL)
    {
        crxutPrintf(_T("\n[CAXA 助手] 无法读取当前图纸的图层表。"));
        return;
    }

    CRxDbLayerTableIterator* pIter = NULL;
    pLayerTable->newIterator(pIter);
    if (pIter == NULL)
    {
        pLayerTable->close();
        crxutPrintf(_T("\n[CAXA 助手] 无法创建图层遍历器。"));
        return;
    }

    crxutPrintf(_T("\n========== 当前图纸图层 =========="));
    int layerCount = 0;

    for (; !pIter->done(); pIter->step())
    {
        CRxDbLayerTableRecord* pRecord = NULL;
        pIter->getRecord(pRecord, CRxDb::kForRead);
        if (pRecord == NULL)
        {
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
