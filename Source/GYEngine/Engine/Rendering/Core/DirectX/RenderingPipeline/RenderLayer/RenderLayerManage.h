#pragma once
#include "../../../../../Interface/DirectXDeviceInterfece.h"
#include "Core/RenderLayer.h"

class GActorObject;
class CComponent;
struct FRenderingData;

struct FSceneDrawStatistics
{
	UINT64 DrawCalls = 0;
	UINT64 Triangles = 0;
};

class FRenderLayerManage :public IDirectXDeviceInterfece
{
	friend class FRenderLayer;
	friend struct FGeometry;
	friend struct FGeometryMap;
public:
	FRenderLayerManage();
	~FRenderLayerManage() = default;

	virtual void Initialize(FGeometryMap* InGeometryMap, FDirectXPipelineState* InDirectXPipelineState);
	virtual void UpdateCalculations(float DeltaTime, const FViewportInfo& ViewportInfo);
	virtual void OnResize(int InWidth, int InHeight);

	virtual void PreDraw(float DeltaTime);
	virtual void Draw(float DeltaTime);
	virtual void PostDraw(float DeltaTime);

	void BeginSceneDrawStatistics(bool bEnabled);
	void EndSceneDrawStatistics();
	const FSceneDrawStatistics& GetSceneDrawStatistics() const { return SceneDrawStatistics; }
	UINT64 GetDeferredGeometryDrawCalls() const { return DeferredGeometryDrawCalls; }

	//需要渲染哪个层
	virtual void Draw(int InLayer,float DeltaTime);
	virtual void FindObjectDraw(float DeltaTime, int InLayer, const CMeshComponent* InKey);

	virtual void BuildPSO();

#if EDITOR_ENGINE
	virtual void HighlightDisplayObject(GActorObject *InObject);
	virtual void HighlightDisplayObject(std::weak_ptr<FRenderingData> RenderingData);
	virtual void HighlightDisplayObject(CComponent *RenderingData);
#endif

	//排序
	virtual void Sort();

	//单独设置PSO
	virtual void ResetPSO(int InLayer);
	virtual void ResetPSO(int InLayer, EPipelineState InPipelineState);

	//渲染 不包含设置PSO
	virtual void DrawMesh(float DeltaTime, int InLayer, ERenderingConditions RC = ERenderingConditions::RC_None);

	std::shared_ptr<FRenderLayer> FindByRenderLayer(int InRenderLayer);

public:
	void Add(int InLayer, std::weak_ptr<FRenderingData> InRenderingData);
	void Remove(int InLayer, std::weak_ptr<FRenderingData> InRenderingData);

	void Clear(int InLayer);
protected:
	std::vector<std::shared_ptr<FRenderLayer>> RenderLayers;

private:
	void RecordDrawCall(UINT TriangleCount);

	template<class T>
	void CreateRenderLayer()
	{
		RenderLayers.push_back(std::make_shared<T>());
	}

	FSceneDrawStatistics SceneDrawStatistics;
	UINT64 DeferredGeometryDrawCalls = 0;
	bool bRecordSceneDrawStatistics = false;
};
