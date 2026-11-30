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
// CAENTITIES support structures.
// Object IDs are used as map keys so entity properties can be associated with
// their layer and linetype records without relying on transient string buffers.
// -----------------------------------------------------------------------------
struct CAEntityLayerInfo
{
    CString name;
    CString linetypeName;
    int colorIndex;
    int lineWeight;
    int entityCount;

    CAEntityLayerInfo()
        : colorIndex(0), lineWeight(0), entityCount(0)
    {
    }
};

// CAXA 2024 CRxDb.lib exports CRxDbEntity::colorIndex(), but does not
// export CRxDbEntity::color() / entityColor(). Classify only what the index
// reliably identifies; this API path cannot distinguish TrueColor.
static const CxCHAR* CAColorModeLabel(int colorIndex)
{
    if (colorIndex == 256)
    {
        return _T("ByLayer");
    }
    if (colorIndex == 0)
    {
        return _T("ByBlock");
    }
    if (colorIndex >= 1 && colorIndex <= 255)
    {
        return _T("索引色(真彩色未区分)");
    }
    return _T("其他");
}

static const CxCHAR* CALineWeightModeLabel(int lineWeight)
{
    if (lineWeight == CRxDb::kLnWtByLayer)
    {
        return _T("ByLayer");
    }
    if (lineWeight == CRxDb::kLnWtByBlock)
    {
        return _T("ByBlock");
    }
    if (lineWeight == CRxDb::kLnWtByLwDefault)
    {
        return _T("Default");
    }
    return _T("固定线宽");
}

// -----------------------------------------------------------------------------
// CAENTITIES: read model-space entities only.
// This command does not recurse into block definitions or paper-space layouts.
// It never opens an entity/table for write and never calls a set*/erase method.
// -----------------------------------------------------------------------------
static void CmdCAEntities()
{
    CRxApDocument* pDoc = (crxDocManager != NULL)
        ? crxDocManager->mdiActiveDocument()
        : NULL;

    if (pDoc == NULL || pDoc->database() == NULL)
    {
        crxutPrintf(_T("\n[CAXA 助手] 当前没有可读取的活动图纸。"));
        return;
    }

    CRxDbDatabase* pDatabase = pDoc->database();

    // Build a linetype ObjectId -> name lookup table.
    std::map<CRxDbObjectId, CString> linetypeNames;
    CRxDbLinetypeTable* pLinetypeTable = NULL;
    if (pDatabase->getSymbolTable(pLinetypeTable, CRxDb::kForRead) == CDraft::eOk
        && pLinetypeTable != NULL)
    {
        CRxDbLinetypeTableIterator* pLinetypeIter = NULL;
        if (pLinetypeTable->newIterator(pLinetypeIter) == CDraft::eOk
            && pLinetypeIter != NULL)
        {
            for (; !pLinetypeIter->done(); pLinetypeIter->step())
            {
                CRxDbObjectId linetypeId;
                if (pLinetypeIter->getRecordId(linetypeId) != CDraft::eOk)
                {
                    continue;
                }

                CRxDbLinetypeTableRecord* pLinetypeRecord = NULL;
                if (pLinetypeIter->getRecord(pLinetypeRecord, CRxDb::kForRead) != CDraft::eOk
                    || pLinetypeRecord == NULL)
                {
                    if (pLinetypeRecord != NULL)
                    {
                        pLinetypeRecord->close();
                    }
                    continue;
                }

                CxCHAR* pName = NULL;
                pLinetypeRecord->getName(pName);
                if (pName != NULL)
                {
                    linetypeNames[linetypeId] = pName;
                    free(pName);
                }

                pLinetypeRecord->close();
            }
            delete pLinetypeIter;
        }
        else if (pLinetypeIter != NULL)
        {
            delete pLinetypeIter;
        }

        pLinetypeTable->close();
    }

    // Build a layer ObjectId -> layer properties lookup table.
    std::map<CRxDbObjectId, CAEntityLayerInfo> layers;
    CRxDbLayerTable* pLayerTable = NULL;
    if (pDatabase->getSymbolTable(pLayerTable, CRxDb::kForRead) != CDraft::eOk
        || pLayerTable == NULL)
    {
        crxutPrintf(_T("\n[CAXA 助手] 无法读取图层表，实体扫描已取消。"));
        return;
    }

    CRxDbLayerTableIterator* pLayerIter = NULL;
    if (pLayerTable->newIterator(pLayerIter) != CDraft::eOk || pLayerIter == NULL)
    {
        if (pLayerIter != NULL)
        {
            delete pLayerIter;
        }
        pLayerTable->close();
        crxutPrintf(_T("\n[CAXA 助手] 无法创建图层遍历器，实体扫描已取消。"));
        return;
    }

    for (; !pLayerIter->done(); pLayerIter->step())
    {
        CRxDbObjectId layerId;
        if (pLayerIter->getRecordId(layerId) != CDraft::eOk)
        {
            continue;
        }

        CRxDbLayerTableRecord* pLayerRecord = NULL;
        if (pLayerIter->getRecord(pLayerRecord, CRxDb::kForRead) != CDraft::eOk
            || pLayerRecord == NULL)
        {
            if (pLayerRecord != NULL)
            {
                pLayerRecord->close();
            }
            continue;
        }

        CAEntityLayerInfo info;
        CxCHAR* pLayerName = NULL;
        pLayerRecord->getName(pLayerName);
        if (pLayerName != NULL)
        {
            info.name = pLayerName;
            free(pLayerName);
        }
        else
        {
            info.name = _T("(无法读取图层名)");
        }

        info.colorIndex = pLayerRecord->color().colorIndex();
        info.lineWeight = static_cast<int>(pLayerRecord->lineWeight());

        const CRxDbObjectId layerLinetypeId = pLayerRecord->linetypeObjectId();
        std::map<CRxDbObjectId, CString>::const_iterator linetypeIt =
            linetypeNames.find(layerLinetypeId);
        if (linetypeIt != linetypeNames.end())
        {
            info.linetypeName = linetypeIt->second;
        }
        else
        {
            info.linetypeName = _T("(未知线型)");
        }

        layers[layerId] = info;
        pLayerRecord->close();
    }

    delete pLayerIter;
    pLayerTable->close();

    // Open model space and enumerate its entities in read-only mode.
    CRxDbBlockTable* pBlockTable = NULL;
    if (pDatabase->getSymbolTable(pBlockTable, CRxDb::kForRead) != CDraft::eOk
        || pBlockTable == NULL)
    {
        crxutPrintf(_T("\n[CAXA 助手] 无法读取块表，实体扫描已取消。"));
        return;
    }

    CRxDbBlockTableRecord* pModelSpace = NULL;
    if (pBlockTable->getAt(CRXDB_MODEL_SPACE, pModelSpace, CRxDb::kForRead) != CDraft::eOk
        || pModelSpace == NULL)
    {
        pBlockTable->close();
        crxutPrintf(_T("\n[CAXA 助手] 无法打开模型空间，实体扫描已取消。"));
        return;
    }
    pBlockTable->close();

    CRxDbBlockTableRecordIterator* pEntityIter = NULL;
    if (pModelSpace->newIterator(pEntityIter, true, true) != CDraft::eOk
        || pEntityIter == NULL)
    {
        if (pEntityIter != NULL)
        {
            delete pEntityIter;
        }
        pModelSpace->close();
        crxutPrintf(_T("\n[CAXA 助手] 无法创建模型空间实体遍历器。"));
        return;
    }

    const int kMaxEntityDetails = 30;
    int entityCount = 0;
    int unreadableCount = 0;
    int printedCount = 0;

    crxutPrintf(_T("\n========== 模型空间实体扫描 =========="));

    for (; !pEntityIter->done(); pEntityIter->step())
    {
        CRxDbEntity* pEntity = NULL;
        if (pEntityIter->getEntity(pEntity, CRxDb::kForRead) != CDraft::eOk
            || pEntity == NULL)
        {
            ++unreadableCount;
            if (pEntity != NULL)
            {
                pEntity->close();
            }
            continue;
        }

        ++entityCount;

        const CRxDbObjectId entityLayerId = pEntity->layerId();
        std::map<CRxDbObjectId, CAEntityLayerInfo>::iterator layerIt =
            layers.find(entityLayerId);

        CString layerName = _T("(未知图层)");
        if (layerIt != layers.end())
        {
            ++layerIt->second.entityCount;
            layerName = layerIt->second.name;
        }

        // Use the symbol exported by the CAXA 2024 CRxDb.lib import library.
        const int colorIndex = static_cast<int>(pEntity->colorIndex());
        const int lineWeight = static_cast<int>(pEntity->lineWeight());

        CString linetypeName = _T("(未知线型)");
        std::map<CRxDbObjectId, CString>::const_iterator entityLinetypeIt =
            linetypeNames.find(pEntity->linetypeId());
        if (entityLinetypeIt != linetypeNames.end())
        {
            linetypeName = entityLinetypeIt->second;
        }

        CRxClass* pEntityClass = pEntity->isA();
        const CxCHAR* pEntityTypeName =
            (pEntityClass != NULL) ? pEntityClass->name() : _T("(未知类型)");

        if (printedCount < kMaxEntityDetails)
        {
            crxutPrintf(
                _T("\n%3d. 类型：%s | 图层：%s | 颜色：%s(%d) | 线型：%s | 线宽：%s(%d)"),
                entityCount,
                pEntityTypeName,
                (LPCTSTR)layerName,
                CAColorModeLabel(colorIndex),
                colorIndex,
                (LPCTSTR)linetypeName,
                CALineWeightModeLabel(lineWeight),
                lineWeight);
            ++printedCount;
        }

        pEntity->close();
    }

    delete pEntityIter;
    pModelSpace->close();

    crxutPrintf(_T("\n--------------------------------------"));
    crxutPrintf(_T("\n模型空间实体总数：%d"), entityCount);
    crxutPrintf(_T("\n读取失败数量：%d"), unreadableCount);
    crxutPrintf(_T("\n实体详情显示：%d / %d"), printedCount, entityCount);

    if (entityCount > printedCount)
    {
        crxutPrintf(_T("\n其余 %d 个实体未逐项显示，仅计入统计。"),
            entityCount - printedCount);
    }

    int layersWithEntities = 0;
    crxutPrintf(_T("\n========== 按图层统计 =========="));
    for (std::map<CRxDbObjectId, CAEntityLayerInfo>::const_iterator it = layers.begin();
        it != layers.end(); ++it)
    {
        const CAEntityLayerInfo& info = it->second;
        if (info.entityCount <= 0)
        {
            continue;
        }

        ++layersWithEntities;
        crxutPrintf(
            _T("\n图层：%s | 实体数：%d | 图层颜色：%d | 图层线型：%s | 图层线宽：%d"),
            (LPCTSTR)info.name,
            info.entityCount,
            info.colorIndex,
            (LPCTSTR)info.linetypeName,
            info.lineWeight);
    }

    if (layersWithEntities == 0 && entityCount > 0)
    {
        crxutPrintf(_T("\n实体已读取，但未能将实体关联到图层记录。"));
    }
    else if (entityCount == 0)
    {
        crxutPrintf(_T("\n模型空间没有读取到实体。若对象位于布局空间或块定义内部，本命令暂不统计。"));
    }

    crxutPrintf(_T("\n线宽单位：1/100 mm；-1=ByLayer，-2=ByBlock，-3=Default。"));
    crxutPrintf(_T("\n本命令只读模型空间，不修改图纸。"));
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
