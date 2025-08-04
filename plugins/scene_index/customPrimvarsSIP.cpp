#include "customPrimvarsSIP.h"

#include <pxr/imaging/hd/containerDataSourceEditor.h>
#include <pxr/imaging/hd/dataSourceLocator.h>
#include <pxr/imaging/hd/overlayContainerDataSource.h>
#include <pxr/imaging/hd/primvarsSchema.h>
#include <pxr/imaging/hd/retainedDataSource.h>
#include <pxr/imaging/hd/sceneIndexPluginRegistry.h>


PXR_NAMESPACE_OPEN_SCOPE

TF_DEFINE_PRIVATE_TOKENS(
    _tokens, 
    ((aiSelfShadow, "aiSelfShadows"))
    ((arnoldSelfShadows, "arnold:self_shadows"))
    );

/// A data source with custom primvars
class _CustomDataSource : public HdContainerDataSource
{
public:
    HD_DECLARE_DATASOURCE(_CustomDataSource);

    TfTokenVector GetNames() override
    {
        TfTokenVector result;
        if (_inputPrimDs) {
            result = _inputPrimDs->GetNames();
        }
        return result;
    }

    HdDataSourceBaseHandle Get(const TfToken& name) override
    {
        HdDataSourceBaseHandle result;
        if (_inputPrimDs) {
            result = _inputPrimDs->Get(name);
        }
        if (name == HdPrimvarsSchemaTokens->primvars) {
            if (HdPrimvarsSchema primvars = HdPrimvarsSchema::GetFromParent(_inputPrimDs)) {
                result = _MapPrimvars(primvars);
            }
        }
        return result;
    }


    HdDataSourceBaseHandle _MapPrimvars(HdPrimvarsSchema primvars)
    {
        HdContainerDataSourceEditor primvarsEditor(primvars.GetContainer());

        // Map attribute
        if (HdPrimvarSchema smoothingPrimvar = primvars.GetPrimvar(_tokens->aiSelfShadow)) {
            if (!primvars.GetPrimvar(_tokens->arnoldSelfShadows)) {
                // Create a primvar with new name but still original value/interpolation/role
                primvarsEditor.Overlay(
                    HdDataSourceLocator(_tokens->arnoldSelfShadows),
                    HdPrimvarSchema::Builder()
                    .SetPrimvarValue(smoothingPrimvar.GetPrimvarValue())
                    .SetInterpolation(smoothingPrimvar.GetInterpolation())
                    .SetRole(smoothingPrimvar.GetRole())
                    .Build());
                // Block the original primvar
                primvarsEditor.Set(
                    HdDataSourceLocator(_tokens->aiSelfShadow),
                    HdBlockDataSource::New());
            }
        }

        return primvarsEditor.Finish();
    }

protected:
    _CustomDataSource(HdContainerDataSourceHandle const& inputDs)
        : _inputPrimDs(inputDs)
    {
    }

private:
    HdContainerDataSourceHandle _inputPrimDs;
};

CustomPrimvarSceneIndexRefPtr CustomPrimvarSceneIndex::New(const HdSceneIndexBaseRefPtr &inputSceneIndex)
{
    return TfCreateRefPtr(new CustomPrimvarSceneIndex(inputSceneIndex));
}

HdSceneIndexPrim CustomPrimvarSceneIndex::GetPrim(const SdfPath &primPath) const
{
    HdSceneIndexPrim prim = _GetInputSceneIndex()->GetPrim(primPath);
    return { prim.primType, _CustomDataSource::New(prim.dataSource) };
}

SdfPathVector CustomPrimvarSceneIndex::GetChildPrimPaths(const SdfPath &primPath) const
{
    return _GetInputSceneIndex()->GetChildPrimPaths(primPath);
}

CustomPrimvarSceneIndex::CustomPrimvarSceneIndex(const HdSceneIndexBaseRefPtr &inputSceneIndex)
    : HdSingleInputFilteringSceneIndexBase(inputSceneIndex)
{
#if PXR_VERSION >= 2308
    SetDisplayName("Arnold: map custom primvars");
#endif
}

void CustomPrimvarSceneIndex::_PrimsAdded(
    const HdSceneIndexBase &sender, const HdSceneIndexObserver::AddedPrimEntries &entries)
{
    if (!_IsObserved()) {
        return;
    }
    // Check if prims added are light and have dependencies, keep the dependencies
    _SendPrimsAdded(entries);
}

void CustomPrimvarSceneIndex::_PrimsRemoved(
    const HdSceneIndexBase &sender, const HdSceneIndexObserver::RemovedPrimEntries &entries)
{
    if (!_IsObserved()) {
        return;
    }
    _SendPrimsRemoved(entries);
}

void CustomPrimvarSceneIndex::_PrimsDirtied(
    const HdSceneIndexBase &sender, const HdSceneIndexObserver::DirtiedPrimEntries &entries)
{
    if (!_IsObserved()) {
        return;
    }
    _SendPrimsDirtied(entries);
}


HdArnoldCustomPrimvarSceneIndexPlugin::HdArnoldCustomPrimvarSceneIndexPlugin() = default;

HdSceneIndexBaseRefPtr HdArnoldCustomPrimvarSceneIndexPlugin::_AppendSceneIndex(
    const HdSceneIndexBaseRefPtr &inputScene, const HdContainerDataSourceHandle &inputArgs)
{
    return CustomPrimvarSceneIndex::New(inputScene);
}

TF_REGISTRY_FUNCTION(TfType) { HdSceneIndexPluginRegistry::Define<HdArnoldCustomPrimvarSceneIndexPlugin>(); }

TF_REGISTRY_FUNCTION(HdSceneIndexPlugin)
{
    const HdSceneIndexPluginRegistry::InsertionPhase insertionPhase = 0;

    HdSceneIndexPluginRegistry::GetInstance().RegisterSceneIndexForRenderer(
        "Arnold", TfToken("HdArnoldCustomPrimvarSceneIndexPlugin"), nullptr, insertionPhase,
        HdSceneIndexPluginRegistry::InsertionOrderAtStart);
}

PXR_NAMESPACE_CLOSE_SCOPE
