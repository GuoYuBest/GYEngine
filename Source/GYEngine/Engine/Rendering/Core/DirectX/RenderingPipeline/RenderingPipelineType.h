#pragma once

inline constexpr unsigned DeferredRenderTargetCount = 4;

enum EPipelineState
{
	Transparent = 0,
	AlphaTest,
	Background,
	Reflector,
	GrayModel = 4,
	Wireframe = 5,
	OrthogonalShadow = 6,
	PerspectiveShadow = 7,
	PointLightShadow = 8,
	Select = 9,
	Operation_Handle = 10,
	Operation_Handle_Rot_Plane = 11,
	State_Normal = 20,
	State_SSAO = 21,
	State_SSAO_Bilateral = 22,
	Opaque_Skinned = 23,
	OrthogonalShadowSkinned = 24,
	PerspectiveShadowSkinned = 25,
	PointLightShadowSkinned = 26,
	State_NormalSkinned = 27,
	State_NormalScreenLighting = 28,
	SelectSkinned = 29,
};

enum ERenderingConditions
{
	RC_None = 0,//全部渲染
	RC_Shadow,//bCastShadow=true 渲染该物体
	RC_ForwardOpaque,
	RC_DeferredOpaque,
};
