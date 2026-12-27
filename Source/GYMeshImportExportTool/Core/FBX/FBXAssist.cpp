#include "ThirdPartyLibrary/FBX/include/fbxsdk.h"
#include "FBXAssist.h"
#include <algorithm>
#include <cstring>
#include <limits>
#include <memory>
#include <set>

#pragma comment(lib, "libfbxsdk.lib")
#pragma comment(lib, "libfbxsdk-md.lib")
#pragma comment(lib, "libfbxsdk-mt.lib")

//FBX基础API
void InitializeSdkObjects(class FbxManager*& InManager, FbxScene*& InScene, bool bLoadPlugins = true);
bool LoadScene(FbxManager* InManager, FbxDocument* InScene, const char* InFilename);
void DestroySdkObjects(FbxManager* InManager);

//和模型相关
bool RecursiveLoadMesh(FbxNode* InNode, FIERenderData& OutData, const FIEParam& InParam);
bool GetMesh(FbxNode* InNode, FIEModel& InModel, const FIEParam& InParam);

//材质相关
void LinkMaterial(FbxGeometry* InGeometry, std::map<int, FIEMaterial>& OutMap);
void LinkMaterialTexture(FbxGeometry* InGeometry,std::map<int, FIEMaterial>& OutMap);
void MaterialMappings(FbxMesh* InGeometry, FIEMesh& OutMesh);

//骨骼动画相关
void LinkSkinnedWidget(FbxMesh* InGeometry, FIEBones& OutBones);
void LoadAnimation(FbxScene* InScene, FIERenderData& InRenderData);

namespace IEAssist
{
	void FbxAMatrixToMatrix4x4(const FbxDouble4x4 *InFBXMatrix,fmatrix_4x4 &OutMatrix)
	{
		OutMatrix.m11 = InFBXMatrix->Buffer()[0][0];
		OutMatrix.m12 = InFBXMatrix->Buffer()[0][1];
		OutMatrix.m13 = InFBXMatrix->Buffer()[0][2];
		OutMatrix.m14 = InFBXMatrix->Buffer()[0][3];

		OutMatrix.m21 = InFBXMatrix->Buffer()[1][0];
		OutMatrix.m22 = InFBXMatrix->Buffer()[1][1];
		OutMatrix.m23 = InFBXMatrix->Buffer()[1][2];
		OutMatrix.m24 = InFBXMatrix->Buffer()[1][3];

		OutMatrix.m31 = InFBXMatrix->Buffer()[2][0];
		OutMatrix.m32 = InFBXMatrix->Buffer()[2][1];
		OutMatrix.m33 = InFBXMatrix->Buffer()[2][2];
		OutMatrix.m34 = InFBXMatrix->Buffer()[2][3];

		OutMatrix.m41 = InFBXMatrix->Buffer()[3][0];
		OutMatrix.m42 = InFBXMatrix->Buffer()[3][1];
		OutMatrix.m43 = InFBXMatrix->Buffer()[3][2];
		OutMatrix.m44 = InFBXMatrix->Buffer()[3][3];
	}
}

void InitializeSdkObjects(FbxManager*& InManager, FbxScene*& InScene, bool bLoadPlugins)
{
	InManager = FbxManager::Create();
	if (!InManager)
	{
		return;
	}

	FbxIOSettings* FBXIO = FbxIOSettings::Create(InManager, IOSROOT);
	if (!FBXIO)
	{
		return;
	}
	InManager->SetIOSettings(FBXIO);

	if (bLoadPlugins)
	{
		FbxString FBXPath = FbxGetApplicationDirectory();
		InManager->LoadPluginsDirectory(FBXPath);
	}

	InScene = FbxScene::Create(InManager, "OK My");
}

bool LoadScene(FbxManager* InManager, FbxDocument* InScene, const char* InFilename)
{
	FFBXVersion SDKVersion;
	FbxManager::GetFileFormatVersion(
		SDKVersion.Major,
		SDKVersion.Minor,
		SDKVersion.Revision);

	FbxImporter* FBXImporterPtr = FbxImporter::Create(InManager, "");
	if (!FBXImporterPtr)
	{
		return false;
	}

	bool bReturn = FBXImporterPtr->Initialize(
		InFilename,
		-1,
		InManager->GetIOSettings());

	FFBXVersion FileVersion;
	FBXImporterPtr->GetFileVersion(
		FileVersion.Major,
		FileVersion.Minor,
		FileVersion.Revision);

	if (!bReturn)
	{
		FBXImporterPtr->Destroy();
		return false;
	}
	bReturn = FBXImporterPtr->Import(InScene);
	FBXImporterPtr->Destroy();

	return bReturn;
}

void GetPolygons(FbxMesh* InMesh, FIEMesh& OutData, const FIEParam& InParam)
{
	int PolygonCount = InMesh->GetPolygonCount();
	FbxVector4* ControlPoints = InMesh->GetControlPoints();

	OutData.VertexData.resize(PolygonCount);
	OutData.FBXDefaultIndexData.resize(PolygonCount * 3);

	int VertexID = 0;
	for (int i = 0; i < PolygonCount; i++)//图元
	{
		FIETriangle& InTriangle = OutData.VertexData[i];

		int PolygonSize = InMesh->GetPolygonSize(i);
		for (int j = 0; j < PolygonSize; j++)
		{
			int ControlPointIndex = InMesh->GetPolygonVertex(i, j);
			OutData.FBXDefaultIndexData[i * PolygonSize + j] = ControlPointIndex;

			int Indexs[3] = { 0,1,2 };
			int CoordinateZSymbol = 1;
			if (!InParam.bOriginalCoordinate)
			{
				Indexs[1] = 2;
				Indexs[2] = 1;

				CoordinateZSymbol = -1;
			}

			{
				//考虑缩放
				FbxDouble3 Scaling = InMesh->GetNode()->LclScaling;

				InTriangle.Vertexs[j].Position.x = ControlPoints[ControlPointIndex].mData[Indexs[0]] * Scaling[Indexs[0]];
				InTriangle.Vertexs[j].Position.y = ControlPoints[ControlPointIndex].mData[Indexs[1]] * Scaling[Indexs[1]];
				InTriangle.Vertexs[j].Position.z = CoordinateZSymbol * ControlPoints[ControlPointIndex].mData[Indexs[2]] * Scaling[Indexs[2]];
			}

			//顶点颜色
			for (int l = 0; l < InMesh->GetElementVertexColorCount(); l++) {}

			//UV
			for (int l = 0; l < InMesh->GetElementUVCount(); ++l)
			{
				FbxGeometryElementUV* TextureUV = InMesh->GetElementUV(l);
				auto ModeType = TextureUV->GetMappingMode();

				auto ReferenceMode = TextureUV->GetReferenceMode();
				if (ModeType == fbxsdk::FbxLayerElement::eByControlPoint)
				{
					if (ReferenceMode == fbxsdk::FbxLayerElement::eDirect)
					{
						FbxVector2 UV = TextureUV->GetDirectArray().GetAt(ControlPointIndex);

						InTriangle.Vertexs[j].UV.x = UV.mData[0];
						InTriangle.Vertexs[j].UV.y = 1.f - UV.mData[1];//V是反的 DX 和 OpenGL不一样
					}
					else if (ReferenceMode == fbxsdk::FbxLayerElement::eIndexToDirect)
					{
						int ID = TextureUV->GetIndexArray().GetAt(ControlPointIndex);

						FbxVector2 UV = TextureUV->GetDirectArray().GetAt(ID);
						InTriangle.Vertexs[j].UV.x = UV.mData[0];
						InTriangle.Vertexs[j].UV.y = 1.f - UV.mData[1];//V是反的 DX 和 OpenGL不一样
					}
				}
				else if (ModeType == fbxsdk::FbxLayerElement::eByPolygonVertex)
				{
					int TextureUVIndex = InMesh->GetTextureUVIndex(i, j);
					FbxVector2 UV = TextureUV->GetDirectArray().GetAt(TextureUVIndex);
					switch (ReferenceMode)
					{
					case fbxsdk::FbxLayerElement::eDirect:
					case fbxsdk::FbxLayerElement::eIndexToDirect:
					{
						FbxVector2 UV = TextureUV->GetDirectArray().GetAt(ControlPointIndex);

						InTriangle.Vertexs[j].UV.x = UV.mData[0];
						InTriangle.Vertexs[j].UV.y = 1.f - UV.mData[1];//V是反的 DX 和 OpenGL不一样
						break;
					}
					}
				}
			}

			//法线
			for (int l = 0; l < InMesh->GetElementNormalCount(); ++l)
			{
				FbxGeometryElementNormal* Normal = InMesh->GetElementNormal(l);
				auto NormalReferenceMode = Normal->GetReferenceMode();

				if (Normal->GetMappingMode() == FbxGeometryElement::eByPolygonVertex)
				{
					switch (NormalReferenceMode)
					{
					case fbxsdk::FbxLayerElement::eDirect:
					{
						FbxVector4 NormalPoint = Normal->GetDirectArray().GetAt(VertexID);

						InTriangle.Vertexs[j].Normal.x = NormalPoint.mData[Indexs[0]];
						InTriangle.Vertexs[j].Normal.y = NormalPoint.mData[Indexs[1]];
						InTriangle.Vertexs[j].Normal.z = NormalPoint.mData[Indexs[2]];

						break;
					}
					case fbxsdk::FbxLayerElement::eIndexToDirect:
					{
						int ID = Normal->GetIndexArray().GetAt(VertexID);

						FbxVector4 NormalPoint = Normal->GetDirectArray().GetAt(ID);
						InTriangle.Vertexs[j].Normal.x = NormalPoint.mData[Indexs[0]];
						InTriangle.Vertexs[j].Normal.y = NormalPoint.mData[Indexs[1]];
						InTriangle.Vertexs[j].Normal.z = NormalPoint.mData[Indexs[2]];
					}
					}
				}
				else if (Normal->GetMappingMode() == FbxGeometryElement::eByControlPoint)
				{
					switch (NormalReferenceMode)
					{
					case fbxsdk::FbxLayerElement::eDirect:
					{
						FbxVector4 NormalPoint = Normal->GetDirectArray().GetAt(ControlPointIndex);
						InTriangle.Vertexs[j].Normal.x = NormalPoint.mData[Indexs[0]];
						InTriangle.Vertexs[j].Normal.y = NormalPoint.mData[Indexs[1]];
						InTriangle.Vertexs[j].Normal.z = NormalPoint.mData[Indexs[2]];
						break;
					}
					case fbxsdk::FbxLayerElement::eIndexToDirect:
					{
						int ID = Normal->GetIndexArray().GetAt(ControlPointIndex);
						FbxVector4 NormalPoint = Normal->GetDirectArray().GetAt(ID);
						InTriangle.Vertexs[j].Normal.x = NormalPoint.mData[Indexs[0]];
						InTriangle.Vertexs[j].Normal.y = NormalPoint.mData[Indexs[1]];
						InTriangle.Vertexs[j].Normal.z = NormalPoint.mData[Indexs[2]];
						break;
					}
					}
				}
			}

			//切线 T
			for (int l = 0; l < InMesh->GetElementTangentCount(); ++l)
			{
				FbxGeometryElementTangent* Tangent = InMesh->GetElementTangent(l);

				if (Tangent->GetMappingMode() == FbxGeometryElement::eByPolygonVertex)
				{
					switch (Tangent->GetReferenceMode())
					{
					case FbxGeometryElement::eDirect:
					{
						FbxVector4 TangentValue = Tangent->GetDirectArray().GetAt(VertexID);

						InTriangle.Vertexs[j].Tangent.x = TangentValue.mData[Indexs[0]];
						InTriangle.Vertexs[j].Tangent.y = TangentValue.mData[Indexs[1]];
						InTriangle.Vertexs[j].Tangent.z = TangentValue.mData[Indexs[2]];
						break;
					}
					case FbxGeometryElement::eIndexToDirect:
					{
						int ID = Tangent->GetIndexArray().GetAt(VertexID);

						FbxVector4 TangentValue = Tangent->GetDirectArray().GetAt(ID);
						InTriangle.Vertexs[j].Tangent.x = TangentValue.mData[Indexs[0]];
						InTriangle.Vertexs[j].Tangent.y = TangentValue.mData[Indexs[1]];
						InTriangle.Vertexs[j].Tangent.z = TangentValue.mData[Indexs[2]];
						break;
					}
					}
				}
			}

			//B
			for (int l = 0; l < InMesh->GetElementBinormalCount(); ++l)
			{
				FbxGeometryElementBinormal* Binormal = InMesh->GetElementBinormal(l);

				if (Binormal->GetMappingMode() == FbxGeometryElement::eByPolygonVertex)
				{
					switch (Binormal->GetReferenceMode())
					{
					case FbxGeometryElement::eDirect:
					{
						Binormal->GetDirectArray().GetAt(VertexID);
						break;
					}
					}
				}
			}

			VertexID++;
		}
	}
}

void GetIndex(FIEMesh& InMesh)
{
	const size_t VertexDataSize = InMesh.VertexData.size() * 3;
	InMesh.IndexData.resize(VertexDataSize);

	for (size_t i = 0; i < VertexDataSize; i++)
	{
		InMesh.IndexData[i] = static_cast<uint16_t>(i);
	}
}

bool GetMesh(FbxNode* InNode, FIEModel& InModel, const FIEParam& InParam)
{
	FbxMesh* NodeMesh = InNode->GetMesh();
	if (!NodeMesh)
	{
		return false;
	}

	const int TriangleCount = NodeMesh->GetPolygonCount();
	if (!NodeMesh->IsTriangleMesh() || TriangleCount <= 0 ||
		TriangleCount > (static_cast<int>((std::numeric_limits<uint16_t>::max)()) + 1) / 3)
	{
		return false;
	}

	const int* Corners = NodeMesh->GetPolygonVertices();
	const int ControlPointCount = NodeMesh->GetControlPointsCount();
	if (!Corners || !NodeMesh->GetControlPoints() ||
		std::any_of(Corners, Corners + TriangleCount * 3, [ControlPointCount](int Index)
		{
			return Index < 0 || Index >= ControlPointCount || Index > (std::numeric_limits<uint16_t>::max)();
		}))
	{
		return false;
	}

	InModel.Name = InNode->GetName();
	InModel.MeshData.push_back(FIEMesh());
	FIEMesh& InMesh = InModel.MeshData[InModel.MeshData.size() - 1];

	GetPolygons(NodeMesh, InMesh, InParam);

	GetIndex(InMesh);

	LinkMaterial(NodeMesh,InModel.MaterialMap);

	LinkMaterialTexture(NodeMesh, InModel.MaterialMap);

	MaterialMappings(NodeMesh,InMesh);

	LinkSkinnedWidget(NodeMesh, InModel.Skeleton.Bones);
	return true;
}

bool RecursiveLoadMesh(FbxNode* InNode, FIERenderData& OutData, const FIEParam& InParam)
{
	if (!InNode)
	{
		return false;
	}

	bool bComplete = true;
	if (InNode->GetNodeAttribute() == NULL)
	{
		//NULL Node
	}
	else
	{
		FbxNodeAttribute::EType AttributeType = (InNode->GetNodeAttribute()->GetAttributeType());

		if (AttributeType == fbxsdk::FbxNodeAttribute::eMesh)
		{
			OutData.ModelData.emplace_back();
			if (!GetMesh(InNode, OutData.ModelData.back(), InParam))
			{
				OutData.ModelData.pop_back();
				bComplete = false;
			}
		}
		else if (AttributeType == fbxsdk::FbxNodeAttribute::eSkeleton)
		{

		}
	}

	for (int i = 0; i < InNode->GetChildCount(); i++)
	{
		bComplete = RecursiveLoadMesh(InNode->GetChild(i), OutData, InParam) && bComplete;
	}
	return bComplete;
}

void DestroySdkObjects(FbxManager* InManager)
{
	if (InManager)
	{
		InManager->Destroy();
	}
}

void LinkMaterial(FbxGeometry *InGeometry ,std::map<int, FIEMaterial>& OutMap)
{
	int MaterialCount = 0;
	FbxNode* Node = NULL;

	if (InGeometry)
	{
		Node = InGeometry->GetNode();
		if (Node)
		{
			MaterialCount = Node->GetMaterialCount();
		}
	}

	if (MaterialCount > 0)
	{
		FbxPropertyT<FbxDouble3> KFbxDouble3;
		FbxPropertyT<FbxDouble> KFbxDouble1;
		FbxColor TheColor;

		for (size_t i = 0; i < MaterialCount; i++)
		{
			FbxSurfaceMaterial *FBXMaterialInst = Node->GetMaterial(i);
			if (!FBXMaterialInst)
			{
				continue;
			}
			FIEMaterial& InMap = OutMap[static_cast<int>(i)];

			//材质名字
			InMap.Name = FBXMaterialInst->GetName();

			if (FBXMaterialInst->GetClassId().Is(FbxSurfacePhong::ClassId))
			{
				KFbxDouble3 = ((FbxSurfacePhong*)FBXMaterialInst)->Ambient;
				TheColor.Set(KFbxDouble3.Get()[0], KFbxDouble3.Get()[1], KFbxDouble3.Get()[2]);
				InMap.Ambient.Update(&TheColor);

				KFbxDouble3 = ((FbxSurfacePhong*)FBXMaterialInst)->Diffuse;
				TheColor.Set(KFbxDouble3.Get()[0], KFbxDouble3.Get()[1], KFbxDouble3.Get()[2]);
				InMap.DiffuseColor.Update(&TheColor);

				KFbxDouble3 = ((FbxSurfacePhong*)FBXMaterialInst)->Specular;
				TheColor.Set(KFbxDouble3.Get()[0], KFbxDouble3.Get()[1], KFbxDouble3.Get()[2]);
				InMap.Specular.Update(&TheColor);

				KFbxDouble3 = ((FbxSurfacePhong*)FBXMaterialInst)->Emissive;
				TheColor.Set(KFbxDouble3.Get()[0], KFbxDouble3.Get()[1], KFbxDouble3.Get()[2]);
				InMap.Emissive.Update(&TheColor);

				KFbxDouble1 = ((FbxSurfacePhong*)FBXMaterialInst)->TransparencyFactor;
				auto Value = 1.0 - KFbxDouble1.Get();
				InMap.Opacity.Update(&Value);

				KFbxDouble1 = ((FbxSurfacePhong*)FBXMaterialInst)->Shininess;
				Value = KFbxDouble1.Get();
				InMap.Shininess.Update(&Value);

				KFbxDouble1 = ((FbxSurfacePhong*)FBXMaterialInst)->ReflectionFactor;
				Value = KFbxDouble1.Get();
				InMap.Reflectivity.Update(&Value);
			}
			else if (FBXMaterialInst->GetClassId().Is(FbxSurfaceLambert::ClassId))
			{
				KFbxDouble3 = ((FbxSurfaceLambert*)FBXMaterialInst)->Ambient;
				TheColor.Set(KFbxDouble3.Get()[0], KFbxDouble3.Get()[1], KFbxDouble3.Get()[2]);
				InMap.Ambient.Update(&TheColor);

				KFbxDouble3 = ((FbxSurfaceLambert*)FBXMaterialInst)->Diffuse;
				TheColor.Set(KFbxDouble3.Get()[0], KFbxDouble3.Get()[1], KFbxDouble3.Get()[2]);
				InMap.DiffuseColor.Update(&TheColor);

				KFbxDouble3 = ((FbxSurfaceLambert*)FBXMaterialInst)->Emissive;
				TheColor.Set(KFbxDouble3.Get()[0], KFbxDouble3.Get()[1], KFbxDouble3.Get()[2]);
				InMap.Emissive.Update(&TheColor);

				KFbxDouble1 = ((FbxSurfaceLambert*)FBXMaterialInst)->TransparencyFactor;
				auto Value = 1.0 - KFbxDouble1.Get();
				InMap.Opacity.Update(&Value);
			}
			else
			{
			}

			//Shading类型
			InMap.ShadingModel = FBXMaterialInst->ShadingModel.Get().Buffer();
		}
	}
}

void MaterialMappings(FbxMesh* InFbxMesh, FIEMesh& OutMesh)
{
	for (int Layer = 0; Layer < InFbxMesh->GetElementMaterialCount(); ++Layer)
	{
		auto* Element = InFbxMesh->GetElementMaterial(Layer);
		if (!Element)
		{
			continue;
		}
		const auto& Indices = Element->GetIndexArray();
		if (Element->GetMappingMode() == FbxLayerElement::eAllSame && Indices.GetCount() > 0)
		{
			const int Material = Indices.GetAt(0);
			for (auto& Triangle : OutMesh.VertexData)
			{
				Triangle.MaterialID = Material;
			}
		}
		else if (Element->GetMappingMode() == FbxLayerElement::eByPolygon)
		{
			const int Count = (std::min)(Indices.GetCount(),
				static_cast<int>(OutMesh.VertexData.size()));
			for (int Face = 0; Face < Count; ++Face)
			{
				OutMesh.VertexData[Face].MaterialID = Indices.GetAt(Face);
			}
		}
	}
}

void LinkSkinnedWidget(FbxMesh* InGeometry, FIEBones& OutBones)
{
	int SkinCount = InGeometry->GetDeformerCount(FbxDeformer::eSkin);

	for (int i = 0; i < SkinCount; i++)
	{
		int ClusterCount = ((FbxSkin*)InGeometry->GetDeformer(i, FbxDeformer::eSkin))->GetClusterCount();
		for (int j = 0; j < ClusterCount; j++)
		{
			if (FbxCluster* Cluster = ((FbxSkin*)InGeometry->GetDeformer(i, FbxDeformer::eSkin))->GetCluster(j))
			{
				if (!Cluster->GetLink())
				{
					continue;
				}
				const int BoneIndex = static_cast<int>(OutBones.size());
				OutBones.emplace_back(Cluster->GetLink()->GetName());
				FIEBone& InBone = OutBones.back();

				int* Indices = Cluster->GetControlPointIndices();
				double* Weights = Cluster->GetControlPointWeights();

				int IndexCount = Cluster->GetControlPointIndicesCount();
				for (int k = 0; k < IndexCount; k++)
				{
					InBone.Widgets.push_back(FIESkinnedWidget(Indices[k], static_cast<float>(Weights[k]), BoneIndex));
				}

				// guoyu:骨骼保存正向的全局绑定矩阵，运行时构建蒙皮矩阵时再求逆。
				FbxAMatrix BindMatrix;
				Cluster->GetTransformLinkMatrix(BindMatrix);
				IEAssist::FbxAMatrixToMatrix4x4(&BindMatrix, InBone.BoneMatrix);
				InBone.bBindPose = true;
			}
		}
	}
}

namespace
{
	std::set<FbxLongLong> GetTrackKeyTimes(FbxNode& Node, FbxAnimStack& Stack)
	{
		std::set<FbxLongLong> Times;
		for (int LayerIndex = 0; LayerIndex < Stack.GetMemberCount<FbxAnimLayer>(); ++LayerIndex)
		{
			FbxAnimLayer* Layer = Stack.GetMember<FbxAnimLayer>(LayerIndex);
			for (const char* Axis : {FBXSDK_CURVENODE_COMPONENT_X, FBXSDK_CURVENODE_COMPONENT_Y, FBXSDK_CURVENODE_COMPONENT_Z})
			{
				for (FbxAnimCurve* Curve : {Node.LclTranslation.GetCurve(Layer, Axis),
					Node.LclRotation.GetCurve(Layer, Axis), Node.LclScaling.GetCurve(Layer, Axis)})
				{
					if (Curve)
					{
						for (int Index = 0; Index < Curve->KeyGetCount(); ++Index)
						{
							Times.insert(Curve->KeyGetTime(Index).Get());
						}
					}
				}
			}
		}
		return Times;
	}

	FIEKey SampleTrack(FbxNode& Node, FbxNode* Parent, FbxTime Time, FbxTime Start)
	{
		const FbxAMatrix Transform = Parent
			? Parent->EvaluateGlobalTransform(Time).Inverse() * Node.EvaluateGlobalTransform(Time)
			: Node.EvaluateGlobalTransform(Time);
		const FbxVector4 Translation = Transform.GetT();
		const FbxVector4 Scale = Transform.GetS();
		const FbxQuaternion Rotation = Transform.GetQ();
		FIEKey Key;
		Key.KeyTime = (Time - Start).GetSecondDouble();
		Key.Translation = fvector_3d(static_cast<float>(Translation[0]), static_cast<float>(Translation[1]), static_cast<float>(Translation[2]));
		Key.Scale = fvector_3d(static_cast<float>(Scale[0]), static_cast<float>(Scale[1]), static_cast<float>(Scale[2]));
		Key.Rotation = fvector_4d(static_cast<float>(Rotation[0]), static_cast<float>(Rotation[1]),
			static_cast<float>(Rotation[2]), static_cast<float>(Rotation[3]));
		return Key;
	}

	bool LoadClip(FbxAnimStack& Stack, const std::vector<FbxNode*>& Nodes,
		const std::vector<int>& Parents, FIEAnimationSequence& OutSequence)
	{
		std::vector<std::set<FbxLongLong>> TrackTimes;
		FbxLongLong FirstKey = (std::numeric_limits<FbxLongLong>::max)();
		FbxLongLong LastKey = (std::numeric_limits<FbxLongLong>::min)();
		for (FbxNode* Node : Nodes)
		{
			TrackTimes.push_back(GetTrackKeyTimes(*Node, Stack));
			const auto& Times = TrackTimes.back();
			if (!Times.empty())
			{
				FirstKey = (std::min)(FirstKey, *Times.begin());
				LastKey = (std::max)(LastKey, *Times.rbegin());
			}
		}

		if (LastKey < FirstKey)
		{
			return false;
		}

		const FbxTimeSpan Span = Stack.GetLocalTimeSpan();
		const FbxTime Start = Span.GetStart() < Span.GetStop() ? Span.GetStart() : FbxTime(FirstKey);
		const FbxTime Stop = Span.GetStart() < Span.GetStop() ? Span.GetStop() : FbxTime(LastKey);
		if (Stop <= Start)
		{
			return false;
		}

		// guoyu:各通道的关键帧时间可以不同，统一在时间并集上用 FBX 求值器采样完整姿态。
		for (size_t Index = 0; Index < Nodes.size(); ++Index)
		{
			auto& Times = TrackTimes[Index];
			Times.insert(Start.Get());
			Times.insert(Stop.Get());
			FIEBoneAnimation Track;
			Track.Name = Nodes[Index]->GetName();
			FbxNode* Parent = Parents[Index] < 0 ? nullptr : Nodes[Parents[Index]];
			for (FbxLongLong Tick : Times)
			{
				const FbxTime Time(Tick);
				if (Start <= Time && Time <= Stop)
				{
					Track.KeyAnim.push_back(SampleTrack(*Nodes[Index], Parent, Time, Start));
				}
			}
			OutSequence.push_back(std::move(Track));
		}
		return true;
	}
}

void LoadAnimation(FbxScene* InScene, FIERenderData& InRenderData)
{
	for (auto& Model : InRenderData.ModelData)
	{
		const auto& Bones = Model.Skeleton.Bones;
		if (Bones.empty())
		{
			continue;
		}

		std::vector<FbxNode*> Nodes;
		std::map<FbxNode*, int> NodeIndices;
		for (const auto& Bone : Bones)
		{
			FbxNode* Node = InScene->FindNodeByName(FbxString(Bone.Name.c_str()));
			if (!Node || !NodeIndices.emplace(Node, static_cast<int>(Nodes.size())).second)
			{
				break;
			}
			Nodes.push_back(Node);
		}
		if (Nodes.size() != Bones.size())
		{
			continue;
		}

		auto& Parents = Model.Skeleton.BoneInherits;
		Parents.assign(Nodes.size(), -1);
		for (size_t Index = 0; Index < Nodes.size(); ++Index)
		{
			for (FbxNode* Parent = Nodes[Index]->GetParent(); Parent; Parent = Parent->GetParent())
			{
				const auto Link = NodeIndices.find(Parent);
				if (Link != NodeIndices.end())
				{
					Parents[Index] = Link->second;
					break;
				}
			}
		}

		for (int Index = 0; Index < InScene->GetSrcObjectCount<FbxAnimStack>(); ++Index)
		{
			FbxAnimStack* Stack = InScene->GetSrcObject<FbxAnimStack>(Index);
			InScene->SetCurrentAnimationStack(Stack);
			FIEAnimationSequence Sequence;
			if (LoadClip(*Stack, Nodes, Parents, Sequence))
			{
				Model.AnimationData.AnimationSequences.emplace(Stack->GetName(), std::move(Sequence));
			}
		}
	}
}

void LinkMaterialTexture(FbxGeometry* InGeometry,std::map<int, FIEMaterial>& OutMap)
{
	int MaterialIndex = -1;
	FbxProperty Property;

	if (InGeometry->GetNode() == NULL)
	{
		return;
	}

	int SurfaceNumber = InGeometry->GetNode()->GetSrcObjectCount<FbxSurfaceMaterial>();
	for (MaterialIndex = 0; MaterialIndex < SurfaceNumber; MaterialIndex++)
	{
		if (FbxSurfaceMaterial* InSurfaceMaterial = InGeometry->GetNode()->GetSrcObject<FbxSurfaceMaterial>(MaterialIndex))
		{
			FIEMaterial &InMaterial = OutMap[MaterialIndex];

			int i = 0;
			FBXSDK_FOR_EACH_TEXTURE(i)
			{
				const char* FindName = FbxLayerElement::sTextureChannelNames[i];
				Property = InSurfaceMaterial->FindProperty(FindName);

				if (Property.IsValid())
				{
					int TextureCount = Property.GetSrcObjectCount<FbxTexture>();
					if (FIEPropertyObject* InProperty = InMaterial.Find(FindName))
					{
						for (int j = 0; j < TextureCount; j++)
						{
							if (FbxLayeredTexture* LayeredTexture = Property.GetSrcObject<FbxLayeredTexture>(j))
							{
							}
							else
							{
								if (FbxTexture* Texture = Property.GetSrcObject<FbxTexture>(j))
								{
									InProperty->TextureName = Texture->GetName();
								
									if (FbxFileTexture* FileTexture = FbxCast<FbxFileTexture>(Texture))
									{
										InProperty->TextureType = "File Texture";
										InProperty->TextureFilename = FileTexture->GetFileName();
									}
									else if(FbxProceduralTexture* ProceduralTexture = FbxCast<FbxProceduralTexture>(Texture))
									{
										InProperty->TextureType = "Procedural Texture";
									}





								}
							}
						}
					}
				}
			}
		}
	}
}

namespace
{
	class FReadOnlyFbxStream final : public FbxStream
	{
	public:
		FReadOnlyFbxStream(const uint8_t* Data, long Size, int ReaderId)
			: Data(Data), Size(Size), ReaderId(ReaderId)
		{
		}

		EState GetState() override { return bOpen ? eOpen : eClosed; }

		bool Open(void*) override
		{
			Position = 0;
			bError = false;
			bOpen = true;
			return true;
		}

		bool Close() override
		{
			Position = 0;
			bOpen = false;
			return true;
		}

		bool Flush() override { return true; }
		int Write(const void*, int) override
		{
			bError = true;
			return 0;
		}

		int Read(void* Destination, int Count) const override
		{
			if (!bOpen || Count < 0 || (!Destination && Count != 0))
			{
				bError = true;
				return 0;
			}

			const int Available = (std::min)(Count, static_cast<int>(Size - Position));
			if (Available > 0)
			{
				std::memcpy(Destination, Data + Position, Available);
				Position += Available;
			}
			return Available;
		}

		int GetReaderID() const override { return ReaderId; }
		int GetWriterID() const override { return -1; }

		void Seek(const FbxInt64& Offset, const FbxFile::ESeekPos& Origin) override
		{
			FbxInt64 Base = 0;
			switch (Origin)
			{
			case FbxFile::eBegin: break;
			case FbxFile::eCurrent: Base = Position; break;
			case FbxFile::eEnd: Base = Size; break;
			default:
				bError = true;
				return;
			}
			if (!bOpen || Offset < -Base || Offset > Size - Base)
			{
				bError = true;
				return;
			}
			Position = static_cast<long>(Base + Offset);
		}

		long GetPosition() const override { return Position; }
		void SetPosition(long NewPosition) override { Seek(NewPosition, FbxFile::eBegin); }
		int GetError() const override { return bError ? 1 : 0; }
		void ClearError() override { bError = false; }

	private:
		const uint8_t* Data;
		long Size;
		int ReaderId;
		mutable long Position = 0;
		mutable bool bError = false;
		bool bOpen = false;
	};

	bool ReadSceneMeshes(FbxScene* Scene, FIERenderData& OutData, const FIEParam& Param)
	{
		bool bComplete = true;
		if (FbxNode* Node = Scene->GetRootNode())
		{
			for (int Index = 0; Index < Node->GetChildCount(); ++Index)
			{
				bComplete = RecursiveLoadMesh(Node->GetChild(Index), OutData, Param) && bComplete;
			}
		}
		LoadAnimation(Scene, OutData);
		return bComplete;
	}
}

namespace FBXAssetImport
{
	void LoadMeshData(const char* InPath, FIERenderData& OutData, const FIEParam& InParam)
	{
		//创建基础管理和场景
		FbxManager* SdkManager = NULL;
		FbxScene* Scene = NULL;

		//初始化场景对象
		InitializeSdkObjects(SdkManager, Scene);

		//读取FBX模型
		FbxString FBXPath(InPath);
		if (!Scene || !LoadScene(SdkManager, Scene, FBXPath.Buffer()))
		{
			DestroySdkObjects(SdkManager);
			return;
		}

		ReadSceneMeshes(Scene, OutData, InParam);
		DestroySdkObjects(SdkManager);
	}

	bool LoadMeshData(const uint8_t* Data, size_t Size, FIERenderData& OutData, const FIEParam& Param)
	{
		if (!Data || Size == 0 || Size > static_cast<size_t>((std::numeric_limits<long>::max)()))
		{
			return false;
		}

		FbxManager* Manager = nullptr;
		FbxScene* Scene = nullptr;
		InitializeSdkObjects(Manager, Scene, false);
		const std::unique_ptr<FbxManager, decltype(&DestroySdkObjects)> ManagerOwner(Manager, DestroySdkObjects);
		if (!Scene || !Manager->GetIOPluginRegistry())
		{
			return false;
		}
		const int ReaderId = Manager->GetIOPluginRegistry()->GetNativeReaderFormat();
		if (ReaderId < 0)
		{
			return false;
		}

		FbxIOSettings* Settings = Manager->GetIOSettings();
		// 导入包由内存读取，禁止 FBX SDK 将内嵌媒体提取到磁盘。
		Settings->SetBoolProp(IMP_FBX_EXTRACT_EMBEDDED_DATA, false);
		FReadOnlyFbxStream Stream(Data, static_cast<long>(Size), ReaderId);
		const auto DestroyImporter = [](FbxImporter* Importer) { Importer->Destroy(); };
		const std::unique_ptr<FbxImporter, decltype(DestroyImporter)> Importer(
			FbxImporter::Create(Manager, ""), DestroyImporter);
		if (!Importer || !Importer->Initialize(&Stream, nullptr, ReaderId, Settings) ||
			!Importer->Import(Scene) || Stream.GetError())
		{
			return false;
		}

		FIERenderData ImportedData;
		if (!ReadSceneMeshes(Scene, ImportedData, Param) || ImportedData.ModelData.empty())
		{
			return false;
		}
		OutData = std::move(ImportedData);
		return true;
	}
}
